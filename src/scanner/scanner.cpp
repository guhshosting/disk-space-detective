// SPDX-License-Identifier: MIT
#include "dsd/scanner/scanner.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>

#include "dsd/filesystem/path_utils.h"

namespace dsd::scanner {

namespace {
constexpr uint64_t kBlockSizeBytes = 512;        // st_blocks is always in 512-byte units
constexpr uint64_t kSparseSlackBytes = 4096;      // tolerance to avoid false sparse positives
}  // namespace

ScanResult Scanner::Scan(const std::string& root_path) {
  ScanResult result;

  struct stat st{};
  if (::lstat(root_path.c_str(), &st) != 0) {
    throw std::runtime_error(root_path + ": " + std::strerror(errno));
  }
  if (!S_ISDIR(st.st_mode)) {
    throw std::runtime_error(root_path + ": not a directory");
  }

  result.root_device_id = static_cast<unsigned long long>(st.st_dev);
  visited_dirs_.insert(HardlinkKey{static_cast<unsigned long long>(st.st_dev),
                                    static_cast<unsigned long long>(st.st_ino)});

  result.root = ScanDirectory(root_path, 0, result.root_device_id, result);
  return result;
}

std::unique_ptr<DirNode> Scanner::ScanDirectory(const std::string& path, int depth,
                                                 unsigned long long root_dev, ScanResult& result) {
  auto node = std::make_unique<DirNode>();
  node->path = path;
  node->depth = depth;

  DIR* dir = ::opendir(path.c_str());
  if (dir == nullptr) {
    node->permission_denied = true;
    result.permission_errors.push_back(dsd::PermissionError{path, std::strerror(errno)});
    return node;
  }

  const int dfd = ::dirfd(dir);
  errno = 0;
  const struct dirent* ent = nullptr;

  while ((ent = ::readdir(dir)) != nullptr) {
    const std::string name = ent->d_name;
    if (name == "." || name == "..") continue;

    struct stat entry_st{};
    if (::fstatat(dfd, name.c_str(), &entry_st, AT_SYMLINK_NOFOLLOW) != 0) {
      // Common causes: entry removed mid-scan (race), or restrictive perms
      // on a specific inode. Record and keep going.
      result.permission_errors.push_back(
          dsd::PermissionError{dsd::fsutil::JoinPath(path, name), std::strerror(errno)});
      node->had_descendant_permission_error = true;
      continue;
    }

    const std::string child_path = dsd::fsutil::JoinPath(path, name);
    const bool original_is_symlink = S_ISLNK(entry_st.st_mode);
    struct stat effective_st = entry_st;

    if (original_is_symlink) {
      if (!options_.follow_symlinks) {
        // Count only the symlink's own small inode footprint; never follow
        // the target. This avoids double counting and cycle risk entirely.
        node->apparent_bytes += static_cast<uint64_t>(entry_st.st_size);
        node->disk_bytes += static_cast<uint64_t>(entry_st.st_blocks) * kBlockSizeBytes;
        node->file_count += 1;
        continue;
      }
      // Explicit opt-in to follow symlinks: resolve the target's stat.
      struct stat target_st{};
      if (::fstatat(dfd, name.c_str(), &target_st, 0) != 0) {
        result.permission_errors.push_back(
            dsd::PermissionError{child_path, std::strerror(errno)});
        continue;
      }
      effective_st = target_st;
    }

    if (S_ISDIR(effective_st.st_mode)) {
      const unsigned long long child_dev = static_cast<unsigned long long>(effective_st.st_dev);
      const bool crosses = (child_dev != root_dev);

      if (crosses && !options_.cross_filesystems) {
        dsd::MountBoundary boundary;
        boundary.path = child_path;
        boundary.fs_type = "(different filesystem)";
        boundary.skipped = true;
        result.mount_boundaries.push_back(std::move(boundary));
        node->subdir_count += 1;
        continue;
      }
      if (crosses) {
        dsd::MountBoundary boundary;
        boundary.path = child_path;
        boundary.fs_type = "(different filesystem)";
        boundary.skipped = false;
        result.mount_boundaries.push_back(std::move(boundary));
      }

      const HardlinkKey dir_key{child_dev, static_cast<unsigned long long>(effective_st.st_ino)};
      if (visited_dirs_.count(dir_key) != 0) {
        // Cycle (only reachable via --follow-symlinks, or unusual bind
        // mounts) — skip to avoid infinite recursion / double counting.
        continue;
      }
      if (depth + 1 > options_.max_traversal_depth) {
        continue;
      }
      visited_dirs_.insert(dir_key);

      std::unique_ptr<DirNode> child_node =
          ScanDirectory(child_path, depth + 1, crosses ? child_dev : root_dev, result);

      node->apparent_bytes += child_node->apparent_bytes;
      node->disk_bytes += child_node->disk_bytes;
      node->file_count += child_node->file_count;
      node->subdir_count += 1 + child_node->subdir_count;
      if (child_node->permission_denied || child_node->had_descendant_permission_error) {
        node->had_descendant_permission_error = true;
      }

      if (options_.collect_directory_tree && depth + 1 <= options_.retain_depth) {
        child_node->is_mount_boundary = crosses;
        node->children.push_back(std::move(child_node));
      }
      continue;
    }

    if (S_ISREG(effective_st.st_mode)) {
      const uint64_t apparent = static_cast<uint64_t>(effective_st.st_size);
      const uint64_t disk = static_cast<uint64_t>(effective_st.st_blocks) * kBlockSizeBytes;

      bool counted = true;
      if (effective_st.st_nlink > 1) {
        const HardlinkKey key{static_cast<unsigned long long>(effective_st.st_dev),
                               static_cast<unsigned long long>(effective_st.st_ino)};
        if (seen_hardlinks_.count(key) != 0) {
          counted = false;
        } else {
          seen_hardlinks_.insert(key);
        }
      }

      node->file_count += 1;
      if (counted) {
        node->apparent_bytes += apparent;
        node->disk_bytes += disk;
      }

      if (options_.collect_large_files && apparent >= options_.min_file_size_bytes) {
        dsd::FileUsage fu;
        fu.path = child_path;
        fu.apparent_bytes = apparent;
        fu.disk_bytes = disk;
        fu.is_symlink = original_is_symlink;
        fu.is_sparse = (disk + kSparseSlackBytes < apparent);
        result.large_files.push_back(std::move(fu));
      }
      continue;
    }

    // Other entry types (fifo, socket, device node): count presence only.
    node->file_count += 1;
  }

  ::closedir(dir);
  return node;
}

}  // namespace dsd::scanner
