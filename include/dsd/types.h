// SPDX-License-Identifier: MIT
// Core shared data types used across the analysis pipeline.
#pragma once

#include <sys/types.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace dsd {

// Severity used for warnings / category findings / overall status.
enum class Severity { Info, Warn, Critical };

std::string SeverityToString(Severity s);

// ---------------------------------------------------------------------------
// Filesystem (mount) information, derived from statvfs(2) + /proc/mounts.
// ---------------------------------------------------------------------------
struct FilesystemInfo {
  std::string mount_point;   // e.g. "/"
  std::string fs_type;       // e.g. "ext4"; "unknown" if not determinable
  std::string source;        // e.g. "/dev/sda1"
  uint64_t total_bytes = 0;
  uint64_t used_bytes = 0;
  uint64_t available_bytes = 0;  // space available to unprivileged users
  double usage_percent = 0.0;    // 0-100, based on total minus free (not avail)
  dev_t device_id = 0;
};

// ---------------------------------------------------------------------------
// A single directory result from the scanner/analyzer.
// ---------------------------------------------------------------------------
struct DirectoryUsage {
  std::string path;
  uint64_t apparent_bytes = 0;  // sum of st_size
  uint64_t disk_bytes = 0;      // sum of st_blocks*512 (actual allocation)
  uint64_t file_count = 0;
  uint64_t subdir_count = 0;
  // True if this path is on a distinct mount that was actually traversed
  // (only possible under --cross-filesystem; boundaries skipped by the
  // default behavior never produce a DirectoryUsage entry at all, so this
  // flag never means "contents were excluded").
  bool is_separate_filesystem = false;
  bool truncated_by_permissions = false;  // some children unreadable
};

// A single large file result.
struct FileUsage {
  std::string path;
  uint64_t apparent_bytes = 0;
  uint64_t disk_bytes = 0;   // actual blocks allocated * 512
  bool is_sparse = false;    // disk_bytes substantially less than apparent
  bool is_symlink = false;
};

struct PermissionError {
  std::string path;
  std::string reason;  // strerror() text
};

struct MountBoundary {
  std::string path;      // path where a different filesystem is mounted
  std::string fs_type;
  bool skipped = true;    // true if we did not descend into it
};

// A file that has been unlinked but is still held open by a process.
struct DeletedOpenFile {
  int pid = 0;
  std::string process_name;
  std::string original_path;  // best-effort, from /proc/<pid>/fd/<n> link text
  uint64_t size_bytes = 0;
};

// A detected "common space consumer" category (cache, logs, journal, etc).
struct CategoryFinding {
  std::string id;             // machine-readable id, e.g. "apt_cache"
  std::string label;          // human label, e.g. "APT package cache"
  std::string path;           // path inspected
  uint64_t disk_bytes = 0;
  bool exists = false;
  Severity severity = Severity::Info;
  bool measured = true;  // true = measured from filesystem, false = inferred
};

// A conservative, non-destructive recommendation tied to a finding.
struct Recommendation {
  std::string title;
  std::string detail;
  std::string command_hint;  // suggested read-only or user-run command, may be empty
  Severity severity = Severity::Info;
  bool implies_deletion = false;  // must always be false in this version
};

// Top-level result bundle produced by the analysis engine.
struct AnalysisResult {
  std::string analyzer_version;
  std::string generated_at_iso8601;
  std::string hostname;
  std::string requested_path;

  FilesystemInfo filesystem;
  std::vector<FilesystemInfo> related_filesystems;  // e.g. /home, /boot if nested

  std::vector<DirectoryUsage> largest_directories;
  std::vector<FileUsage> largest_files;
  std::vector<MountBoundary> mount_boundaries;
  std::vector<PermissionError> permission_errors;
  std::vector<CategoryFinding> categories;
  std::vector<DeletedOpenFile> deleted_open_files;
  bool deleted_open_scan_attempted = false;
  bool deleted_open_scan_limited = false;  // true if /proc access was partially denied

  std::vector<Recommendation> recommendations;

  Severity overall_severity = Severity::Info;

  bool crossed_filesystems = false;  // whether traversal was allowed to cross mounts
  bool followed_symlinks = false;
};

}  // namespace dsd
