// SPDX-License-Identifier: MIT
#include "dsd/cli/args.h"

#include <vector>

#include "test_framework.h"

using dsd::cli::CliOptions;
using dsd::cli::Command;
using dsd::cli::ParseArgs;
using dsd::cli::UsageError;

namespace {

// Builds a fake argv from a list of strings and calls ParseArgs. Keeps a
// std::vector<std::string> alive alongside argv so the char* pointers
// remain valid for the duration of the call.
CliOptions Parse(std::vector<std::string> tokens) {
  std::vector<char*> argv;
  argv.push_back(const_cast<char*>("disk-space-detective"));
  for (auto& t : tokens) argv.push_back(const_cast<char*>(t.c_str()));
  return ParseArgs(static_cast<int>(argv.size()), argv.data());
}

}  // namespace

TEST_CASE("ParseArgs: no arguments shows help") {
  CliOptions opts = Parse({});
  CHECK(opts.command == Command::Help);
  CHECK(opts.show_help);
}

TEST_CASE("ParseArgs: --help and --version work as top-level flags") {
  CHECK(Parse({"--help"}).command == Command::Help);
  CHECK(Parse({"-h"}).command == Command::Help);
  CHECK(Parse({"--version"}).command == Command::Version);
}

TEST_CASE("ParseArgs: recognizes all five subcommands") {
  CHECK(Parse({"analyze"}).command == Command::Analyze);
  CHECK(Parse({"largest", "/"}).command == Command::Largest);
  CHECK(Parse({"files", "/"}).command == Command::Files);
  CHECK(Parse({"report", "/"}).command == Command::Report);
  CHECK(Parse({"version"}).command == Command::Version);
}

TEST_CASE("ParseArgs: unknown subcommand throws UsageError") {
  bool threw = false;
  try {
    Parse({"bogus"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);
}

TEST_CASE("ParseArgs: path argument is captured for path-taking subcommands") {
  CliOptions opts = Parse({"largest", "/home"});
  CHECK(opts.has_path);
  CHECK(opts.path == "/home");
}

TEST_CASE("ParseArgs: version subcommand rejects a path argument") {
  bool threw = false;
  try {
    Parse({"version", "extra"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);
}

TEST_CASE("ParseArgs: only one positional path argument is allowed") {
  bool threw = false;
  try {
    Parse({"largest", "/home", "/var"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);
}

TEST_CASE("ParseArgs: --depth requires an integer value") {
  CliOptions opts = Parse({"largest", "/var", "--depth", "2"});
  CHECK(opts.has_depth);
  CHECK(opts.depth == 2);

  bool threw = false;
  try {
    Parse({"largest", "/var", "--depth"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);

  threw = false;
  try {
    Parse({"largest", "/var", "--depth", "notanumber"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);

  threw = false;
  try {
    Parse({"largest", "/var", "--depth", "-1"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);
}

TEST_CASE("ParseArgs: --min-size stores raw text for later byte parsing") {
  CliOptions opts = Parse({"files", "/", "--min-size", "1G"});
  CHECK(opts.has_min_size);
  CHECK(opts.min_size_text == "1G");
}

TEST_CASE("ParseArgs: --format accepts text/json/markdown case-insensitively") {
  CHECK(Parse({"analyze", "--format", "json"}).format == dsd::output::Format::Json);
  CHECK(Parse({"analyze", "--format", "JSON"}).format == dsd::output::Format::Json);
  CHECK(Parse({"analyze", "--format", "markdown"}).format == dsd::output::Format::Markdown);
  CHECK(Parse({"analyze", "--format", "md"}).format == dsd::output::Format::Markdown);
  CHECK(Parse({"analyze", "--format", "text"}).format == dsd::output::Format::Text);
}

TEST_CASE("ParseArgs: --format rejects unknown values") {
  bool threw = false;
  try {
    Parse({"analyze", "--format", "xml"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);
}

TEST_CASE("ParseArgs: boolean flags set expected fields") {
  CliOptions opts = Parse({"analyze", "--verbose", "--quiet", "--no-color", "--cross-filesystem",
                            "--follow-symlinks"});
  CHECK(opts.verbose);
  CHECK(opts.quiet);
  CHECK(opts.no_color);
  CHECK(opts.cross_filesystem);
  CHECK(opts.follow_symlinks);
}

TEST_CASE("ParseArgs: --output captures a file path") {
  CliOptions opts = Parse({"report", "/", "--output", "/tmp/out.json"});
  CHECK(opts.has_output_file);
  CHECK(opts.output_file == "/tmp/out.json");
}

TEST_CASE("ParseArgs: unknown flags are rejected, not silently ignored") {
  bool threw = false;
  try {
    Parse({"analyze", "--totally-made-up-flag"});
  } catch (const UsageError&) {
    threw = true;
  }
  CHECK(threw);
}

TEST_CASE("ParseArgs: non-path-taking subcommand still allows global flags") {
  CliOptions opts = Parse({"version", "--no-color"});
  CHECK(opts.command == Command::Version);
  CHECK(opts.no_color);
}
