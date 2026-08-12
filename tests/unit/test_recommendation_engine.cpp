// SPDX-License-Identifier: MIT
#include "dsd/recommendations/recommendation_engine.h"

#include "test_framework.h"

using dsd::AnalysisResult;
using dsd::CategoryFinding;
using dsd::Recommendation;
using dsd::Severity;
using dsd::recommendations::BuildRecommendations;

namespace {

// Every recommendation produced by this engine must be non-destructive:
// implies_deletion must always be false, per the project's core safety
// invariant. This helper is reused across several test cases below.
void CheckNoneImplyDeletion(const std::vector<Recommendation>& recs) {
  for (const auto& r : recs) {
    CHECK(!r.implies_deletion);
  }
}

}  // namespace

TEST_CASE("RecommendationEngine: empty result produces no recommendations") {
  AnalysisResult result;
  result.filesystem.usage_percent = 10.0;
  auto recs = BuildRecommendations(result);
  CHECK(recs.empty());
}

TEST_CASE("RecommendationEngine: known category with usage produces a hint-backed recommendation") {
  AnalysisResult result;
  CategoryFinding finding;
  finding.id = "systemd_journal";
  finding.label = "systemd journal files";
  finding.path = "/var/log/journal";
  finding.disk_bytes = 8ULL * 1024 * 1024 * 1024;  // ~8.7 GiB-ish, matches spec's example
  finding.exists = true;
  finding.severity = Severity::Info;
  finding.measured = true;
  result.categories.push_back(finding);

  auto recs = BuildRecommendations(result);
  REQUIRE(!recs.empty());
  bool found_journal_rec = false;
  for (const auto& r : recs) {
    if (r.command_hint.find("journalctl") != std::string::npos) found_journal_rec = true;
  }
  CHECK(found_journal_rec);
  CheckNoneImplyDeletion(recs);
}

TEST_CASE("RecommendationEngine: category finding with zero bytes is not recommended") {
  AnalysisResult result;
  CategoryFinding finding;
  finding.id = "apt_cache";
  finding.label = "APT package cache";
  finding.path = "/var/cache/apt";
  finding.disk_bytes = 0;
  finding.exists = true;
  result.categories.push_back(finding);

  auto recs = BuildRecommendations(result);
  CHECK(recs.empty());
}

TEST_CASE("RecommendationEngine: category finding that does not exist is skipped") {
  AnalysisResult result;
  CategoryFinding finding;
  finding.id = "docker";
  finding.label = "Docker storage";
  finding.path = "/var/lib/docker";
  finding.disk_bytes = 5ULL * 1024 * 1024 * 1024;
  finding.exists = false;  // e.g. docker not installed
  result.categories.push_back(finding);

  auto recs = BuildRecommendations(result);
  CHECK(recs.empty());
}

TEST_CASE("RecommendationEngine: old_kernels finding is always Info severity and inferred, never deletion") {
  AnalysisResult result;
  CategoryFinding finding;
  finding.id = "old_kernels";
  finding.label = "Old kernel packages";
  finding.exists = true;
  finding.measured = false;  // inferred, not sized
  result.categories.push_back(finding);

  auto recs = BuildRecommendations(result);
  REQUIRE(recs.size() == 1);
  CHECK(recs[0].severity == Severity::Info);
  CheckNoneImplyDeletion(recs);
}

TEST_CASE("RecommendationEngine: permission errors surface a dedicated recommendation") {
  AnalysisResult result;
  result.permission_errors.push_back({"/root", "Permission denied"});
  result.permission_errors.push_back({"/etc/ssl/private", "Permission denied"});

  auto recs = BuildRecommendations(result);
  bool found = false;
  for (const auto& r : recs) {
    if (r.title.find("could not be fully analyzed") != std::string::npos) found = true;
  }
  CHECK(found);
  CheckNoneImplyDeletion(recs);
}

TEST_CASE("RecommendationEngine: deleted-open files surface a dedicated recommendation") {
  AnalysisResult result;
  dsd::DeletedOpenFile f;
  f.pid = 1234;
  f.process_name = "myapp";
  f.size_bytes = 500ULL * 1024 * 1024;
  result.deleted_open_files.push_back(f);

  auto recs = BuildRecommendations(result);
  bool found = false;
  for (const auto& r : recs) {
    if (r.title.find("Deleted-but-open") != std::string::npos) found = true;
  }
  CHECK(found);
  CheckNoneImplyDeletion(recs);
}

TEST_CASE("RecommendationEngine: filesystem >=90% usage yields a Critical recommendation") {
  AnalysisResult result;
  result.filesystem.mount_point = "/";
  result.filesystem.usage_percent = 95.0;

  auto recs = BuildRecommendations(result);
  bool found_critical = false;
  for (const auto& r : recs) {
    if (r.severity == Severity::Critical) found_critical = true;
  }
  CHECK(found_critical);
  CheckNoneImplyDeletion(recs);
}

TEST_CASE("RecommendationEngine: filesystem 75-90% usage yields a Warn recommendation, not Critical") {
  AnalysisResult result;
  result.filesystem.mount_point = "/";
  result.filesystem.usage_percent = 80.0;

  auto recs = BuildRecommendations(result);
  bool found_warn = false, found_critical = false;
  for (const auto& r : recs) {
    if (r.severity == Severity::Warn) found_warn = true;
    if (r.severity == Severity::Critical) found_critical = true;
  }
  CHECK(found_warn);
  CHECK(!found_critical);
}

TEST_CASE("RecommendationEngine: filesystem below 75% usage yields no fullness recommendation") {
  AnalysisResult result;
  result.filesystem.mount_point = "/";
  result.filesystem.usage_percent = 40.0;

  auto recs = BuildRecommendations(result);
  for (const auto& r : recs) {
    CHECK(r.title.find("Filesystem") == std::string::npos);
  }
}

TEST_CASE("RecommendationEngine: malformed filesystem info (total_bytes=0) does not crash or warn") {
  AnalysisResult result;
  result.filesystem.mount_point = "/weird";
  result.filesystem.total_bytes = 0;
  result.filesystem.used_bytes = 0;
  result.filesystem.usage_percent = 0.0;  // degenerate; matches filesystem_info.cpp's zero-total guard

  auto recs = BuildRecommendations(result);
  for (const auto& r : recs) {
    CHECK(r.title.find("Filesystem") == std::string::npos);
  }
  CheckNoneImplyDeletion(recs);
}

TEST_CASE("RecommendationEngine: unknown category id without a hint entry is skipped safely") {
  AnalysisResult result;
  CategoryFinding finding;
  finding.id = "some_future_category_not_in_hint_table";
  finding.label = "Mystery category";
  finding.disk_bytes = 1000000;
  finding.exists = true;
  result.categories.push_back(finding);

  // Should not crash or throw for an id with no matching hint entry.
  auto recs = BuildRecommendations(result);
  CHECK(recs.empty());
}
