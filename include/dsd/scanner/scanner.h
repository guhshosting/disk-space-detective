// SPDX-License-Identifier: MIT
// Directory tree scanner. This is the only component that walks the
// filesystem; everything else (analysis, recommendations, output) consumes
// its results. Design goals, in priority order:
//
//   1. Correctness: never double-count hardlinked data, never silently
//      swallow permission errors, never cross filesystem boundaries unless
//      explicitly asked to, never follow symlinks unless explicitly asked to.
//   2. Performance: single pass per directory, uses openat/fstatat with
//      dirfd to avoid repeated path resolution, uses dirent d_type to avoid
//      redundant stat() calls where the filesystem provides it.
//   3. Bounded memory: the directory tree is only materialized down to
//      `retain_depth`; below that, subtree totals are folded into the
//      ancestor node without allocating a node per directory. This keeps
//      memory roughly proportional to "number of directories near the
//      surface", not "number of files on the whole disk".
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "dsd/types.h"

namespace dsd::scanner {

struct ScanOptions {
  bool cross_filesystems = false;   // if false, do not descend into other mounts
  bool follow_symlinks = false;     // if false, symlinked dirs are not traversed
  bool collect_directory_tree = true;
  bool collect_large_files = false;
  uint64_t min_file_size_bytes = 0;  // only used when collect_large_files
  int retain_depth = 1;              // materialize DirNode children up to this depth
  int max_traversal_depth = 4096;    // hard safety cap against pathological cycles
};

// A materialized node in the retained portion of the directory tree.
struct DirNode {
  std::string path;
  int depth = 0;
  uint64_t apparent_bytes = 0;
  uint64_t disk_bytes = 0;
  uint64_t file_count = 0;
  uint64_t subdir_count = 0;
  // True only when this node's contents are on a different filesystem AND
  // were actually traversed (i.e. --cross-filesystem was in effect for this
  // scan). Mount points skipped by the default boundary-respecting behavior
  // are never materialized as a DirNode at all -- they are recorded only in
  // ScanResult::mount_boundaries with skipped=true, never appear here, and
  // therefore never end up in DirectoryUsage::is_separate_filesystem output.
  bool is_mount_boundary = false;
  bool permission_denied = false;      // this directory itself could not be opened
  bool had_descendant_permission_error = false;
  std::vector<std::unique_ptr<DirNode>> children;
};

struct ScanResult {
  std::unique_ptr<DirNode> root;
  std::vector<dsd::FileUsage> large_files;
  std::vector<dsd::PermissionError> permission_errors;
  std::vector<dsd::MountBoundary> mount_boundaries;
  unsigned long long root_device_id = 0;
};

class Scanner {
 public:
  explicit Scanner(ScanOptions options) : options_(std::move(options)) {}

  // Scans starting at `root_path`, which must already be an absolute,
  // existing directory path. Never throws for expected runtime conditions
  // (permission errors, cycles, missing entries) — those are reported in
  // ScanResult. May throw std::runtime_error only if root_path itself is
  // not a readable directory at all (nothing to scan).
  ScanResult Scan(const std::string& root_path);

 private:
  struct HardlinkKey {
    unsigned long long dev;
    unsigned long long ino;
    bool operator==(const HardlinkKey& o) const { return dev == o.dev && ino == o.ino; }
  };
  struct HardlinkKeyHash {
    size_t operator()(const HardlinkKey& k) const noexcept {
      return std::hash<unsigned long long>()(k.dev) ^ (std::hash<unsigned long long>()(k.ino) << 1);
    }
  };

  ScanOptions options_;
  std::unordered_set<HardlinkKey, HardlinkKeyHash> seen_hardlinks_;
  std::unordered_set<HardlinkKey, HardlinkKeyHash> visited_dirs_;  // cycle guard when following symlinks

  std::unique_ptr<DirNode> ScanDirectory(const std::string& path, int depth, unsigned long long root_dev,
                                          ScanResult& result);
};

}  // namespace dsd::scanner
