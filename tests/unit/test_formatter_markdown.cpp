// SPDX-License-Identifier: MIT
#include "dsd/output/formatter.h"

#include "test_framework.h"

using dsd::AnalysisResult;
using dsd::output::Format;
using dsd::output::FormatOptions;
using dsd::output::FormatResult;
using dsd::output::ReportMode;

TEST_CASE("Markdown formatter: includes headings for each report section") {
  AnalysisResult r;
  r.filesystem.mount_point = "/";
  r.filesystem.fs_type = "ext4";

  FormatOptions opts;
  opts.format = Format::Markdown;
  opts.mode = ReportMode::Report;
  std::string md = FormatResult(r, opts);

  CHECK(md.find("## Filesystem") != std::string::npos);
  CHECK(md.find("## Largest Directories") != std::string::npos);
  CHECK(md.find("## Largest Files") != std::string::npos);
  CHECK(md.find("## Potential Space Consumers") != std::string::npos);
}

TEST_CASE("Markdown formatter: empty sections render an explicit 'none found' notice, not an empty table") {
  AnalysisResult r;
  FormatOptions opts;
  opts.format = Format::Markdown;
  opts.mode = ReportMode::Report;
  std::string md = FormatResult(r, opts);

  CHECK(md.find("_None found") != std::string::npos);
}

TEST_CASE("Markdown formatter: directory table rows contain human-readable sizes") {
  AnalysisResult r;
  dsd::DirectoryUsage dir;
  dir.path = "/var/log";
  dir.disk_bytes = 5ULL * 1024 * 1024 * 1024;  // 5 GiB
  dir.file_count = 10;
  r.largest_directories.push_back(dir);

  FormatOptions opts;
  opts.format = Format::Markdown;
  std::string md = FormatResult(r, opts);
  CHECK(md.find("/var/log") != std::string::npos);
  CHECK(md.find("GiB") != std::string::npos);
}

TEST_CASE("Markdown formatter: permission-limited directories are annotated in notes") {
  AnalysisResult r;
  dsd::DirectoryUsage dir;
  dir.path = "/root";
  dir.truncated_by_permissions = true;
  r.largest_directories.push_back(dir);

  FormatOptions opts;
  opts.format = Format::Markdown;
  std::string md = FormatResult(r, opts);
  CHECK(md.find("permission-limited") != std::string::npos);
}

TEST_CASE("Markdown formatter: deleted-open-file original_path hidden by default, shown under --verbose") {
  AnalysisResult r;
  r.deleted_open_scan_attempted = true;
  dsd::DeletedOpenFile f;
  f.pid = 99;
  f.process_name = "worker";
  f.original_path = "/home/carol/finances/statement.csv";
  f.size_bytes = 512;
  r.deleted_open_files.push_back(f);

  FormatOptions default_opts;
  default_opts.format = Format::Markdown;
  default_opts.mode = ReportMode::Report;
  std::string md_default = FormatResult(r, default_opts);
  CHECK(md_default.find("finances") == std::string::npos);
  CHECK(md_default.find("worker") != std::string::npos);

  FormatOptions verbose_opts;
  verbose_opts.format = Format::Markdown;
  verbose_opts.mode = ReportMode::Report;
  verbose_opts.verbose = true;
  std::string md_verbose = FormatResult(r, verbose_opts);
  CHECK(md_verbose.find("/home/carol/finances/statement.csv") != std::string::npos);
}

TEST_CASE("Markdown formatter: category severity tags are rendered as bracketed labels") {
  AnalysisResult r;
  dsd::CategoryFinding cat;
  cat.id = "systemd_journal";
  cat.label = "systemd journal files";
  cat.path = "/var/log/journal";
  cat.disk_bytes = 1024ULL * 1024 * 1024;
  cat.exists = true;
  cat.severity = dsd::Severity::Warn;
  r.categories.push_back(cat);

  FormatOptions opts;
  opts.format = Format::Markdown;
  std::string md = FormatResult(r, opts);
  CHECK(md.find("[WARN]") != std::string::npos);
  CHECK(md.find("systemd journal files") != std::string::npos);
}
