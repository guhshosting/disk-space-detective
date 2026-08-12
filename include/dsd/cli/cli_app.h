// SPDX-License-Identifier: MIT
// Top-level CLI application entry point, called directly from main().
#pragma once

namespace dsd::cli {

// Parses arguments, runs the requested subcommand, writes output, and
// returns the process exit code (see exit_codes.h).
int RunCli(int argc, char** argv);

}  // namespace dsd::cli
