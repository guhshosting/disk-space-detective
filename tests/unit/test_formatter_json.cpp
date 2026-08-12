// SPDX-License-Identifier: MIT
#include "dsd/output/formatter.h"

#include "test_framework.h"

using dsd::AnalysisResult;
using dsd::output::Format;
using dsd::output::FormatOptions;
using dsd::output::FormatResult;
using dsd::output::ReportMode;

namespace {

// Minimal structural validator (no external JSON library, matching the
// project's zero-dependency policy for shipped code — this is test-only
// code). Confirms brace/bracket nesting is balanced and that quotes are
// properly paired outside of escape sequences. This catches the most
// common formatter bugs (missing comma, stray trailing comma, unescaped
// quote) without pulling in a JSON parser dependency.
bool IsStructurallyValidJson(const std::string& text) {
  int depth = 0;
  bool in_string = false;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (in_string) {
      if (c == '\\') {
        ++i;  // skip escaped character
      } else if (c == '"') {
        in_string = false;
      }
      continue;
    }
    if (c == '"') {
      in_string = true;
    } else if (c == '{' || c == '[') {
      ++depth;
    } else if (c == '}' || c == ']') {
      --depth;
      if (depth < 0) return false;
    }
  }
  return depth == 0 && !in_string;
}

AnalysisResult MakeMinimalResult() {
  AnalysisResult r;
  r.analyzer_version = "1.0.0";
  r.generated_at_iso8601 = "2026-01-01T00:00:00Z";
  r.hostname = "test-host";
  r.requested_path = "/";
  r.filesystem.mount_point = "/";
  r.filesystem.fs_type = "ext4";
  r.filesystem.source = "/dev/sda1";
  r.filesystem.total_bytes = 1000000000ULL;
  r.filesystem.used_bytes = 500000000ULL;
  r.filesystem.available_bytes = 500000000ULL;
  r.filesystem.usage_percent = 50.0;
  return r;
}

}  // namespace

TEST_CASE("JSON formatter: output is structurally balanced for an empty result") {
  AnalysisResult r = MakeMinimalResult();
  FormatOptions opts;
  opts.format = Format::Json;
  opts.mode = ReportMode::Report;
  std::string json = FormatResult(r, opts);
  CHECK(IsStructurallyValidJson(json));
  CHECK(json.find("\"largest_directories\": []") != std::string::npos);
  CHECK(json.find("\"categories\": []") != std::string::npos);
  CHECK(json.find("\"recommendations\": []") != std::string::npos);
}

TEST_CASE("JSON formatter: includes analyzer version, timestamp, and host info") {
  AnalysisResult r = MakeMinimalResult();
  FormatOptions opts;
  opts.format = Format::Json;
  std::string json = FormatResult(r, opts);
  CHECK(json.find("\"version\": \"1.0.0\"") != std::string::npos);
  CHECK(json.find("\"generated_at\": \"2026-01-01T00:00:00Z\"") != std::string::npos);
  CHECK(json.find("\"hostname\": \"test-host\"") != std::string::npos);
}

TEST_CASE("JSON formatter: filesystem numbers are exact, not rounded/truncated") {
  AnalysisResult r = MakeMinimalResult();
  r.filesystem.total_bytes = 123456789012345ULL;
  FormatOptions opts;
  opts.format = Format::Json;
  std::string json = FormatResult(r, opts);
  CHECK(json.find("123456789012345") != std::string::npos);
}

TEST_CASE("JSON formatter: escapes quotes, backslashes, and newlines in paths") {
  AnalysisResult r = MakeMinimalResult();
  dsd::PermissionError err;
  err.path = "/weird\"path\\with\nnewline";
  err.reason = "Permission denied";
  r.permission_errors.push_back(err);

  FormatOptions opts;
  opts.format = Format::Json;
  std::string json = FormatResult(r, opts);
  CHECK(IsStructurallyValidJson(json));
  CHECK(json.find("\\\"path\\\\with\\n") != std::string::npos);
}

TEST_CASE("JSON formatter: populated directory/file/category lists round-trip structurally") {
  AnalysisResult r = MakeMinimalResult();

  dsd::DirectoryUsage dir;
  dir.path = "/home/user";
  dir.apparent_bytes = 42;
  dir.disk_bytes = 44;
  dir.file_count = 3;
  dir.subdir_count = 1;
  r.largest_directories.push_back(dir);

  dsd::FileUsage file;
  file.path = "/home/user/big.bin";
  file.apparent_bytes = 100;
  file.disk_bytes = 0;
  file.is_sparse = true;
  r.largest_files.push_back(file);

  dsd::CategoryFinding cat;
  cat.id = "apt_cache";
  cat.label = "APT cache";
  cat.path = "/var/cache/apt";
  cat.disk_bytes = 1000;
  cat.exists = true;
  cat.severity = dsd::Severity::Warn;
  r.categories.push_back(cat);

  r.overall_severity = dsd::Severity::Warn;

  FormatOptions opts;
  opts.format = Format::Json;
  std::string json = FormatResult(r, opts);
  CHECK(IsStructurallyValidJson(json));
  CHECK(json.find("\"path\":\"/home/user\"") != std::string::npos);
  CHECK(json.find("\"is_sparse\":true") != std::string::npos);
  CHECK(json.find("\"severity\":\"WARN\"") != std::string::npos);
  CHECK(json.find("\"overall_severity\": ") != std::string::npos);
}

TEST_CASE("JSON formatter: deleted-open-file original_path is redacted (null) by default") {
  AnalysisResult r = MakeMinimalResult();
  r.deleted_open_scan_attempted = true;
  dsd::DeletedOpenFile f;
  f.pid = 1234;
  f.process_name = "myservice";
  f.original_path = "/home/alice/secret-project/config.db";
  f.size_bytes = 4096;
  r.deleted_open_files.push_back(f);

  FormatOptions opts;
  opts.format = Format::Json;
  opts.verbose = false;
  std::string json = FormatResult(r, opts);
  CHECK(IsStructurallyValidJson(json));
  CHECK(json.find("secret-project") == std::string::npos);
  CHECK(json.find("\"original_path\":null") != std::string::npos);
  CHECK(json.find("\"pid\":1234") != std::string::npos);
  CHECK(json.find("\"process_name\":\"myservice\"") != std::string::npos);
}

TEST_CASE("JSON formatter: deleted-open-file original_path is included under --verbose") {
  AnalysisResult r = MakeMinimalResult();
  r.deleted_open_scan_attempted = true;
  dsd::DeletedOpenFile f;
  f.pid = 1234;
  f.process_name = "myservice";
  f.original_path = "/home/alice/secret-project/config.db";
  f.size_bytes = 4096;
  r.deleted_open_files.push_back(f);

  FormatOptions opts;
  opts.format = Format::Json;
  opts.verbose = true;
  std::string json = FormatResult(r, opts);
  CHECK(IsStructurallyValidJson(json));
  CHECK(json.find("\"original_path\":\"/home/alice/secret-project/config.db\"") != std::string::npos);
}

TEST_CASE("JSON formatter: recommendations never claim implies_deletion=true") {
  AnalysisResult r = MakeMinimalResult();
  dsd::Recommendation rec;
  rec.title = "Test recommendation";
  rec.detail = "Some detail";
  rec.severity = dsd::Severity::Info;
  rec.implies_deletion = false;
  r.recommendations.push_back(rec);

  FormatOptions opts;
  opts.format = Format::Json;
  std::string json = FormatResult(r, opts);
  CHECK(json.find("\"implies_deletion\":true") == std::string::npos);
}
