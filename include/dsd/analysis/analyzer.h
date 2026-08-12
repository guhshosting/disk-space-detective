// SPDX-License-Identifier: MIT
// The analysis engine: orchestrates the scanner, filesystem info gathering,
// category detection, deleted-open-file detection, and recommendation
// engine into a single AnalysisResult. This is the layer that all CLI
// subcommands (analyze/largest/files/report) call into — none of them talk
// to the scanner or /proc directly.
#pragma once

#include <stdexcept>
#include <string>

#include "dsd/types.h"

namespace dsd::analysis {

struct AnalysisOptions {
  std::string requested_path = "/";
  bool cross_filesystems = false;
  bool follow_symlinks = false;
  int directory_depth = 1;         // how many levels of directories to retain/report
  bool collect_large_files = false;
  uint64_t min_file_size_bytes = 100ULL * 1024 * 1024;  // default 100 MiB
  bool detect_categories = true;
  bool detect_deleted_open_files = true;
  int top_n_directories = 20;
  int top_n_files = 50;
};

// Thrown for unrecoverable setup errors (e.g. requested_path does not
// exist or is not a directory). Recoverable, expected runtime conditions
// (permission errors on subdirectories, missing /proc access, etc.) are
// captured inside AnalysisResult instead of thrown.
class AnalysisError : public std::runtime_error {
 public:
  explicit AnalysisError(const std::string& what) : std::runtime_error(what) {}
};

dsd::AnalysisResult RunAnalysis(const AnalysisOptions& options);

}  // namespace dsd::analysis
