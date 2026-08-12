// SPDX-License-Identifier: MIT
// Test-only helpers for building throwaway filesystem fixtures under a
// unique temporary directory, so unit tests never depend on or mutate the
// developer's real filesystem.
#pragma once

#include <cstdint>
#include <string>

namespace dsd::testing {

class TempDir {
 public:
  TempDir();
  ~TempDir();
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;

  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

// Recursively removes a directory tree. Best-effort; used both by TempDir's
// destructor and directly by tests that need to clean up mid-test.
void RemoveTree(const std::string& path);

std::string JoinPath(const std::string& a, const std::string& b);

void MakeDir(const std::string& path);
void WriteFile(const std::string& path, uint64_t size_bytes);
void MakeSymlink(const std::string& target, const std::string& link_path);
void MakeHardlink(const std::string& existing, const std::string& new_path);
void MakeSparseFile(const std::string& path, uint64_t logical_size_bytes);
void RemoveFile(const std::string& path);
void SetMode(const std::string& path, unsigned mode);

}  // namespace dsd::testing
