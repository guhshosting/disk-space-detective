// SPDX-License-Identifier: MIT
// Small path helper utilities used throughout the scanner and CLI.
#pragma once

#include <string>

namespace dsd::fsutil {

// Joins a directory path and a child name with exactly one '/' between them,
// handling the case where `dir` already ends in '/'.
std::string JoinPath(const std::string& dir, const std::string& name);

// Resolves a path to an absolute, symlink-free canonical form using
// realpath(3). Throws std::runtime_error if the path does not exist or
// cannot be resolved.
std::string CanonicalizePath(const std::string& path);

// Returns true if `child` is equal to or a descendant of `parent`
// (both must already be absolute/canonical paths).
bool IsSameOrSubPath(const std::string& parent, const std::string& child);

}  // namespace dsd::fsutil
