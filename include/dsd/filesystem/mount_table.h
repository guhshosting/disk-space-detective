// SPDX-License-Identifier: MIT
// Parses /proc/mounts (or a supplied stream, for testability) into a list of
// mount entries, and provides lookups used to determine filesystem type and
// mount point boundaries for a given path.
#pragma once

#include <istream>
#include <string>
#include <vector>

namespace dsd::fsutil {

struct MountEntry {
  std::string source;       // e.g. "/dev/sda1", "tmpfs"
  std::string target;       // mount point, e.g. "/", "/boot"
  std::string fs_type;      // e.g. "ext4", "tmpfs", "overlay"
  std::string options;      // raw mount options string
};

class MountTable {
 public:
  // Loads from /proc/mounts. Returns an empty table (not an error) if the
  // file cannot be read; callers should treat missing mount info as
  // "unknown" rather than fatal, since analysis should still proceed.
  static MountTable LoadFromProc();

  // Parses mount entries from an arbitrary stream, using the standard
  // fstab-like format used by /proc/mounts: "source target fstype options dump pass".
  // Exposed for unit testing without touching the real filesystem.
  static MountTable ParseStream(std::istream& in);

  const std::vector<MountEntry>& entries() const { return entries_; }

  // Finds the mount entry whose target is the longest prefix match of the
  // given (already-resolved/absolute) path. Returns nullptr if the table is
  // empty. This mirrors how the kernel resolves which filesystem "owns" a
  // path when multiple mounts are nested (e.g. "/" and "/home").
  const MountEntry* FindMountForPath(const std::string& absolute_path) const;

 private:
  std::vector<MountEntry> entries_;
};

}  // namespace dsd::fsutil
