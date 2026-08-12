// SPDX-License-Identifier: MIT
#include "fixture_utils.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace dsd::testing {

std::string JoinPath(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  if (a.back() == '/') return a + b;
  return a + "/" + b;
}

void MakeDir(const std::string& path) {
  if (::mkdir(path.c_str(), 0755) != 0 && errno != EEXIST) {
    throw std::runtime_error("mkdir failed: " + path + ": " + std::strerror(errno));
  }
}

void WriteFile(const std::string& path, uint64_t size_bytes) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f.is_open()) throw std::runtime_error("cannot create file: " + path);
  std::vector<char> chunk(4096, 'x');
  uint64_t remaining = size_bytes;
  while (remaining > 0) {
    const uint64_t n = remaining < chunk.size() ? remaining : chunk.size();
    f.write(chunk.data(), static_cast<std::streamsize>(n));
    remaining -= n;
  }
}

void MakeSymlink(const std::string& target, const std::string& link_path) {
  if (::symlink(target.c_str(), link_path.c_str()) != 0) {
    throw std::runtime_error("symlink failed: " + link_path + ": " + std::strerror(errno));
  }
}

void MakeHardlink(const std::string& existing, const std::string& new_path) {
  if (::link(existing.c_str(), new_path.c_str()) != 0) {
    throw std::runtime_error("link failed: " + new_path + ": " + std::strerror(errno));
  }
}

void MakeSparseFile(const std::string& path, uint64_t logical_size_bytes) {
  int fd = ::open(path.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0644);
  if (fd < 0) throw std::runtime_error("open failed: " + path + ": " + std::strerror(errno));
  if (::ftruncate(fd, static_cast<off_t>(logical_size_bytes)) != 0) {
    ::close(fd);
    throw std::runtime_error("ftruncate failed: " + path + ": " + std::strerror(errno));
  }
  ::close(fd);
}

void RemoveFile(const std::string& path) { ::unlink(path.c_str()); }

void SetMode(const std::string& path, unsigned mode) {
  if (::chmod(path.c_str(), mode) != 0) {
    throw std::runtime_error("chmod failed: " + path + ": " + std::strerror(errno));
  }
}

void RemoveTree(const std::string& path) {
  struct stat st{};
  if (::lstat(path.c_str(), &st) != 0) return;

  if (S_ISDIR(st.st_mode)) {
    // Ensure we can list/delete inside, even if a test left it locked down.
    ::chmod(path.c_str(), 0755);
    DIR* dir = ::opendir(path.c_str());
    if (dir != nullptr) {
      struct dirent* ent = nullptr;
      while ((ent = ::readdir(dir)) != nullptr) {
        std::string name = ent->d_name;
        if (name == "." || name == "..") continue;
        RemoveTree(JoinPath(path, name));
      }
      ::closedir(dir);
    }
    ::rmdir(path.c_str());
  } else {
    ::unlink(path.c_str());
  }
}

TempDir::TempDir() {
  char tmpl[] = "/tmp/dsd_test_XXXXXX";
  char* result = ::mkdtemp(tmpl);
  if (result == nullptr) {
    throw std::runtime_error(std::string("mkdtemp failed: ") + std::strerror(errno));
  }
  path_ = result;
}

TempDir::~TempDir() { RemoveTree(path_); }

}  // namespace dsd::testing
