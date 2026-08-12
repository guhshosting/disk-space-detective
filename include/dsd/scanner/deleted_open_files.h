// SPDX-License-Identifier: MIT
// Detects files that have been unlinked (deleted) from the directory tree
// but are still held open by a running process, so their disk space has not
// actually been reclaimed yet. This is a common, often surprising, source of
// "missing" disk space (e.g. a crashed log rotation, or a browser holding a
// large deleted cache file open).
#pragma once

#include <string>
#include <vector>

#include "dsd/types.h"

namespace dsd::scanner {

struct DeletedOpenScanOutcome {
  std::vector<dsd::DeletedOpenFile> files;
  bool attempted = false;   // false only if /proc itself is unavailable
  bool limited = true;      // true if any process's fd list could not be read
};

// Scans /proc/<pid>/fd/* for symlinks pointing at unlinked inodes. `proc_root`
// defaults to "/proc" but is overridable for testing against a synthetic
// directory tree that mimics /proc's shape.
DeletedOpenScanOutcome ScanDeletedOpenFiles(const std::string& proc_root = "/proc");

}  // namespace dsd::scanner
