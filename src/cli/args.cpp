// SPDX-License-Identifier: MIT
#include "dsd/cli/args.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace dsd::cli {

namespace {

std::string ToLower(const std::string& s) {
  std::string out = s;
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return std::tolower(c); });
  return out;
}

bool CommandTakesPath(Command c) {
  return c == Command::Analyze || c == Command::Largest || c == Command::Files || c == Command::Report;
}

// Consumes the next argv element as the value for `flag_name`, throwing a
// clear UsageError if there isn't one.
std::string RequireValue(const std::vector<std::string>& args, size_t& i, const std::string& flag_name) {
  if (i + 1 >= args.size()) {
    throw UsageError("option '" + flag_name + "' requires a value");
  }
  return args[++i];
}

int ParseIntOrThrow(const std::string& text, const std::string& flag_name) {
  try {
    size_t consumed = 0;
    int value = std::stoi(text, &consumed);
    if (consumed != text.size()) throw std::invalid_argument("trailing characters");
    if (value < 0) throw std::invalid_argument("negative");
    return value;
  } catch (const std::exception&) {
    throw UsageError("option '" + flag_name + "' expects a non-negative integer, got '" + text + "'");
  }
}

}  // namespace

CliOptions ParseArgs(int argc, char** argv) {
  std::vector<std::string> args;
  for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

  CliOptions opts;

  if (args.empty()) {
    opts.command = Command::Help;
    opts.show_help = true;
    return opts;
  }

  // First non-flag token determines the subcommand, unless the very first
  // token is a top-level --help/--version.
  size_t start = 0;
  const std::string first = args[0];
  if (first == "--help" || first == "-h") {
    opts.command = Command::Help;
    opts.show_help = true;
    return opts;
  }
  if (first == "--version") {
    opts.command = Command::Version;
    opts.show_version = true;
    return opts;
  }

  if (first == "analyze") opts.command = Command::Analyze;
  else if (first == "largest") opts.command = Command::Largest;
  else if (first == "files") opts.command = Command::Files;
  else if (first == "report") opts.command = Command::Report;
  else if (first == "version") opts.command = Command::Version;
  else if (first == "help") opts.command = Command::Help;
  else if (!first.empty() && first[0] == '-') {
    throw UsageError("unknown option before subcommand: '" + first + "'. Run with --help for usage.");
  } else {
    throw UsageError("unknown subcommand: '" + first + "'. Expected one of: analyze, largest, files, report, version. Run with --help for usage.");
  }
  start = 1;

  bool path_set = false;

  for (size_t i = start; i < args.size(); ++i) {
    const std::string& a = args[i];

    if (a == "--help" || a == "-h") {
      opts.show_help = true;
      continue;
    }
    if (a == "--version") {
      opts.show_version = true;
      continue;
    }
    if (a == "--verbose" || a == "-v") {
      opts.verbose = true;
      continue;
    }
    if (a == "--quiet" || a == "-q") {
      opts.quiet = true;
      continue;
    }
    if (a == "--no-color") {
      opts.no_color = true;
      continue;
    }
    if (a == "--cross-filesystem" || a == "-x" || a == "--one-file-system=false") {
      opts.cross_filesystem = true;
      continue;
    }
    if (a == "--follow-symlinks") {
      opts.follow_symlinks = true;
      continue;
    }
    if (a == "--format") {
      const std::string v = ToLower(RequireValue(args, i, a));
      if (v == "text") opts.format = dsd::output::Format::Text;
      else if (v == "json") opts.format = dsd::output::Format::Json;
      else if (v == "markdown" || v == "md") opts.format = dsd::output::Format::Markdown;
      else throw UsageError("invalid --format value '" + v + "' (expected text, json, or markdown)");
      continue;
    }
    if (a == "--output" || a == "-o") {
      opts.has_output_file = true;
      opts.output_file = RequireValue(args, i, a);
      continue;
    }
    if (a == "--depth") {
      opts.has_depth = true;
      opts.depth = ParseIntOrThrow(RequireValue(args, i, a), a);
      continue;
    }
    if (a == "--min-size") {
      opts.has_min_size = true;
      opts.min_size_text = RequireValue(args, i, a);
      continue;
    }

    if (!a.empty() && a[0] == '-' && a != "-") {
      throw UsageError("unknown option: '" + a + "'. Run with --help for usage.");
    }

    // Positional argument: the path to analyze.
    if (!CommandTakesPath(opts.command)) {
      throw UsageError("the '" + first + "' subcommand does not accept a path argument");
    }
    if (path_set) {
      throw UsageError("only one path argument is allowed (got an extra: '" + a + "')");
    }
    opts.path = a;
    opts.has_path = true;
    path_set = true;
  }

  return opts;
}

}  // namespace dsd::cli
