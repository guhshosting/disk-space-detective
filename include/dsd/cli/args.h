// SPDX-License-Identifier: MIT
// Command-line argument parsing. Deliberately hand-rolled rather than
// depending on getopt/argp: the CLI surface is small (5 subcommands, a
// dozen flags) and a tiny dedicated parser is easier to unit test and keeps
// the dependency footprint at zero.
#pragma once

#include <stdexcept>
#include <string>
#include <vector>

#include "dsd/output/formatter.h"

namespace dsd::cli {

enum class Command { Analyze, Largest, Files, Report, Version, Help, None };

class UsageError : public std::runtime_error {
 public:
  explicit UsageError(const std::string& what) : std::runtime_error(what) {}
};

struct CliOptions {
  Command command = Command::None;
  std::string path;
  bool has_path = false;

  bool has_depth = false;
  int depth = 0;

  bool has_min_size = false;
  std::string min_size_text;

  bool cross_filesystem = false;
  bool follow_symlinks = false;
  bool verbose = false;
  bool quiet = false;
  bool no_color = false;

  dsd::output::Format format = dsd::output::Format::Text;
  bool has_output_file = false;
  std::string output_file;

  bool show_help = false;
  bool show_version = false;
};

// Parses argv[1..argc). Throws UsageError with a human-readable message on
// any malformed input (unknown flag, missing value, unknown subcommand,
// more than one positional path argument, etc).
CliOptions ParseArgs(int argc, char** argv);

}  // namespace dsd::cli
