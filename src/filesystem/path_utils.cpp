// SPDX-License-Identifier: MIT
#include "dsd/filesystem/path_utils.h"

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace dsd::fsutil {

std::string JoinPath(const std::string& dir, const std::string& name) {
  if (dir.empty()) return name;
  if (dir.back() == '/') return dir + name;
  return dir + "/" + name;
}

std::string CanonicalizePath(const std::string& path) {
  char resolved[PATH_MAX];
  if (::realpath(path.c_str(), resolved) == nullptr) {
    throw std::runtime_error(path + ": " + std::strerror(errno));
  }
  return std::string(resolved);
}

bool IsSameOrSubPath(const std::string& parent, const std::string& child) {
  if (parent == child) return true;
  if (parent == "/") return true;
  if (child.size() > parent.size() && child.compare(0, parent.size(), parent) == 0 &&
      child[parent.size()] == '/') {
    return true;
  }
  return false;
}

}  // namespace dsd::fsutil
