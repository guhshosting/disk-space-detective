// SPDX-License-Identifier: MIT
// Centralized, documented exit codes. Keep these in sync with README.md,
// the man page, and docs/ARCHITECTURE.md.
#pragma once

namespace dsd::cli {

enum ExitCode {
  kExitSuccess = 0,          // completed, full read access throughout
  kExitRuntimeError = 1,     // could not complete (bad path, I/O failure, etc.)
  kExitUsageError = 2,       // invalid command line arguments
  kExitPartialResults = 3,   // completed, but one or more paths were not readable
};

}  // namespace dsd::cli
