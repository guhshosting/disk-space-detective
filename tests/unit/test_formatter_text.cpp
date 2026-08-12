// SPDX-License-Identifier: MIT
#include "dsd/output/formatter.h"

#include "test_framework.h"

using dsd::AnalysisResult;
using dsd::output::Format;
using dsd::output::FormatOptions;
using dsd::output::FormatResult;
using dsd::output::ReportMode;

namespace {

AnalysisResult MakeResultWithDeletedOpenFile() {
  AnalysisResult r;
  r.filesystem.mount_point = "/";
  r.filesystem.fs_type = "ext4";
  r.deleted_open_scan_attempted = true;
  dsd::DeletedOpenFile f;
  f.pid = 4242;
  f.process_name = "logger";
  f.original_path = "/home/bob/private-notes/diary.txt";
  f.size_bytes = 2048;
  r.deleted_open_files.push_back(f);
  return r;
}

}  // namespace

TEST_CASE("Text formatter: deleted-open-file original_path is hidden by default") {
  AnalysisResult r = MakeResultWithDeletedOpenFile();
  FormatOptions opts;
  opts.format = Format::Text;
  opts.mode = ReportMode::Report;
  opts.color_enabled = false;
  opts.verbose = false;
  std::string text = FormatResult(r, opts);
  CHECK(text.find("private-notes") == std::string::npos);
  CHECK(text.find("logger") != std::string::npos);
  CHECK(text.find("4242") != std::string::npos);
}

TEST_CASE("Text formatter: deleted-open-file original_path is shown under --verbose") {
  AnalysisResult r = MakeResultWithDeletedOpenFile();
  FormatOptions opts;
  opts.format = Format::Text;
  opts.mode = ReportMode::Report;
  opts.color_enabled = false;
  opts.verbose = true;
  std::string text = FormatResult(r, opts);
  CHECK(text.find("/home/bob/private-notes/diary.txt") != std::string::npos);
}

TEST_CASE("Text formatter: recommendations section always states read-only guarantee") {
  AnalysisResult r;
  FormatOptions opts;
  opts.format = Format::Text;
  opts.mode = ReportMode::Report;
  opts.color_enabled = false;
  std::string text = FormatResult(r, opts);
  CHECK(text.find("No files were modified. This tool is read-only.") != std::string::npos);
}
