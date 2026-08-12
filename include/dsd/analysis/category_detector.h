// SPDX-License-Identifier: MIT
// Detects common, well-known sources of disk usage/waste (package caches,
// logs, journals, trash, thumbnail/browser caches, container/flatpak/snap
// storage, old kernels). All detection is read-only: it stats/measures
// existing paths, it never deletes or modifies anything.
#pragma once

#include <string>
#include <vector>

#include "dsd/types.h"

namespace dsd::analysis {

// Runs all built-in category probes and returns findings for the ones that
// exist and are non-trivially sized. `home_dir` is the current user's home
// directory (only the invoking user's caches are inspected — inspecting
// other users' home directories would require elevated privileges and is
// intentionally out of scope). Populates `permission_errors_out` with any
// access failures encountered while measuring category sizes so callers can
// merge them into the overall permission error report.
std::vector<dsd::CategoryFinding> DetectCategories(const std::string& home_dir,
                                                    uint64_t filesystem_total_bytes,
                                                    std::vector<dsd::PermissionError>* permission_errors_out);

}  // namespace dsd::analysis
