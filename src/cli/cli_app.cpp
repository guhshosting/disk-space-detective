// SPDX-License-Identifier: MIT
#include "dsd/cli/cli_app.h"

#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <iostream>

#include "dsd/analysis/analyzer.h"
#include "dsd/cli/args.h"
#include "dsd/cli/exit_codes.h"
#include "dsd/filesystem/byte_format.h"
#include "dsd/output/formatter.h"
#include "dsd/version.h"

namespace dsd::cli {

namespace {

constexpr uint64_t kDefaultFilesMinSize = 100ULL * 1024 * 1024;    // 100 MiB
constexpr uint64_t kDefaultAnalyzeMinSize = 1024ULL * 1024 * 1024;  // 1 GiB
constexpr uint64_t kDefaultReportMinSize = 500ULL * 1024 * 1024;    // 500 MiB

void PrintHelp(std::ostream& os) {
  os <<
      "Disk Space Detective " << dsd::kVersionString << "\n"
      "A read-only Linux disk-usage investigator.\n"
      "\n"
      "USAGE\n"
      "  disk-space-detective <command> [PATH] [options]\n"
      "\n"
      "COMMANDS\n"
      "  analyze [PATH]   Concise filesystem usage overview with warnings (default PATH: /)\n"
      "  largest [PATH]   Show the largest directories under PATH (default: /)\n"
      "  files   [PATH]   Show unusually large individual files under PATH (default: /)\n"
      "  report  [PATH]   Full report: filesystem, directories, files, categories,\n"
      "                   deleted-open files, and recommendations\n"
      "  version          Print version information\n"
      "  --help, -h       Show this help text\n"
      "\n"
      "OPTIONS\n"
      "  --depth N            Directory levels to report (default: 1 for 'analyze'/'largest', 2 for 'report')\n"
      "  --min-size SIZE      Minimum file size to report, e.g. 500M, 1G, 2GiB (default: 100M for 'files')\n"
      "  --cross-filesystem   Traverse into mounted filesystems instead of stopping at boundaries\n"
      "  --follow-symlinks    Follow symbolic links to directories (off by default; cycle-safe)\n"
      "  --format FORMAT      Output format: text (default), json, or markdown\n"
      "  --output FILE        Write output to FILE instead of stdout\n"
      "  --verbose, -v        Include additional detail, including deleted-open-file\n"
      "                       paths (redacted by default in all formats)\n"
      "  --quiet, -q          Suppress the banner/header lines\n"
      "  --no-color           Disable ANSI colors (auto-disabled when stdout is not a terminal)\n"
      "  --version            Print version information\n"
      "  --help, -h           Show this help text\n"
      "\n"
      "EXAMPLES\n"
      "  disk-space-detective analyze\n"
      "  disk-space-detective largest /var --depth 2\n"
      "  disk-space-detective files /home --min-size 1G\n"
      "  disk-space-detective report / --format json --output report.json\n"
      "\n"
      "EXIT CODES\n"
      "  0  success, full read access throughout\n"
      "  1  runtime error (invalid path, I/O failure)\n"
      "  2  usage error (invalid arguments)\n"
      "  3  success, but some paths could not be read (partial results)\n"
      "\n"
      "SAFETY\n"
      "  This tool is strictly read-only. It never deletes, moves, or modifies any file,\n"
      "  and never changes permissions, package-manager state, or running services.\n";
}

void PrintVersion(std::ostream& os) {
  os << dsd::kProgramName << " " << dsd::kVersionString << "\n";
}

bool StdoutIsTerminal() {
  return ::isatty(STDOUT_FILENO) != 0;
}

dsd::output::ReportMode ModeForCommand(Command c) {
  switch (c) {
    case Command::Analyze: return dsd::output::ReportMode::Analyze;
    case Command::Largest: return dsd::output::ReportMode::Largest;
    case Command::Files: return dsd::output::ReportMode::Files;
    case Command::Report: return dsd::output::ReportMode::Report;
    default: return dsd::output::ReportMode::Analyze;
  }
}

dsd::analysis::AnalysisOptions BuildAnalysisOptions(const CliOptions& cli) {
  dsd::analysis::AnalysisOptions opts;
  opts.requested_path = cli.has_path ? cli.path : "/";
  opts.cross_filesystems = cli.cross_filesystem;
  opts.follow_symlinks = cli.follow_symlinks;

  switch (cli.command) {
    case Command::Analyze:
      opts.directory_depth = cli.has_depth ? cli.depth : 1;
      opts.collect_large_files = true;
      opts.min_file_size_bytes = cli.has_min_size ? dsd::fsutil::ParseSizeToBytes(cli.min_size_text) : kDefaultAnalyzeMinSize;
      opts.detect_categories = true;
      opts.detect_deleted_open_files = false;
      opts.top_n_directories = 10;
      opts.top_n_files = 10;
      break;
    case Command::Largest:
      opts.directory_depth = cli.has_depth ? cli.depth : 1;
      opts.collect_large_files = false;
      opts.detect_categories = false;
      opts.detect_deleted_open_files = false;
      opts.top_n_directories = 30;
      break;
    case Command::Files:
      opts.directory_depth = 0;
      opts.collect_large_files = true;
      opts.min_file_size_bytes = cli.has_min_size ? dsd::fsutil::ParseSizeToBytes(cli.min_size_text) : kDefaultFilesMinSize;
      opts.detect_categories = false;
      opts.detect_deleted_open_files = false;
      opts.top_n_files = 200;
      break;
    case Command::Report:
    default:
      opts.directory_depth = cli.has_depth ? cli.depth : 2;
      opts.collect_large_files = true;
      opts.min_file_size_bytes = cli.has_min_size ? dsd::fsutil::ParseSizeToBytes(cli.min_size_text) : kDefaultReportMinSize;
      opts.detect_categories = true;
      opts.detect_deleted_open_files = true;
      opts.top_n_directories = 30;
      opts.top_n_files = 100;
      break;
  }
  return opts;
}

}  // namespace

int RunCli(int argc, char** argv) {
  CliOptions cli;
  try {
    cli = ParseArgs(argc, argv);
  } catch (const UsageError& e) {
    std::cerr << "disk-space-detective: " << e.what() << "\n";
    std::cerr << "Run 'disk-space-detective --help' for usage.\n";
    return kExitUsageError;
  }

  if (cli.show_help || cli.command == Command::Help) {
    PrintHelp(std::cout);
    return kExitSuccess;
  }
  if (cli.show_version || cli.command == Command::Version) {
    PrintVersion(std::cout);
    return kExitSuccess;
  }

  dsd::analysis::AnalysisOptions analysis_options;
  try {
    analysis_options = BuildAnalysisOptions(cli);
  } catch (const std::exception& e) {
    std::cerr << "disk-space-detective: " << e.what() << "\n";
    return kExitUsageError;
  }

  dsd::AnalysisResult result;
  try {
    result = dsd::analysis::RunAnalysis(analysis_options);
  } catch (const dsd::analysis::AnalysisError& e) {
    std::cerr << "disk-space-detective: " << e.what() << "\n";
    return kExitRuntimeError;
  } catch (const std::exception& e) {
    std::cerr << "disk-space-detective: unexpected error: " << e.what() << "\n";
    return kExitRuntimeError;
  }

  dsd::output::FormatOptions fmt_options;
  fmt_options.format = cli.format;
  fmt_options.mode = ModeForCommand(cli.command);
  fmt_options.verbose = cli.verbose;
  fmt_options.quiet = cli.quiet;
  fmt_options.color_enabled = !cli.no_color && cli.format == dsd::output::Format::Text &&
                              !cli.has_output_file && StdoutIsTerminal();

  const std::string rendered = dsd::output::FormatResult(result, fmt_options);

  if (cli.has_output_file) {
    std::ofstream out(cli.output_file, std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
      std::cerr << "disk-space-detective: cannot write to '" << cli.output_file << "'\n";
      return kExitRuntimeError;
    }
    out << rendered;
  } else {
    std::cout << rendered;
  }

  return result.permission_errors.empty() ? kExitSuccess : kExitPartialResults;
}

}  // namespace dsd::cli
