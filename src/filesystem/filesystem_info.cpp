// SPDX-License-Identifier: MIT
#include "dsd/filesystem/filesystem_info.h"

#include <sys/stat.h>
#include <sys/statvfs.h>

#include <cerrno>
#include <cstring>

namespace dsd::fsutil {

unsigned long long QueryDeviceId(const std::string& path) {
  struct stat st{};
  if (::lstat(path.c_str(), &st) != 0) {
    throw FilesystemQueryError(path + ": " + std::strerror(errno));
  }
  return static_cast<unsigned long long>(st.st_dev);
}

FilesystemInfo QueryFilesystemInfo(const std::string& path, const MountTable& mounts) {
  struct statvfs vfs{};
  if (::statvfs(path.c_str(), &vfs) != 0) {
    throw FilesystemQueryError(path + ": " + std::strerror(errno));
  }

  FilesystemInfo info;

  // f_frsize is the fragment size, the correct multiplier for block counts
  // per POSIX; f_bsize is sometimes different (e.g. reported preferred I/O
  // size) so we prefer f_frsize when available and non-zero.
  const uint64_t block_size = vfs.f_frsize != 0 ? vfs.f_frsize : vfs.f_bsize;

  info.total_bytes = static_cast<uint64_t>(vfs.f_blocks) * block_size;
  const uint64_t free_bytes = static_cast<uint64_t>(vfs.f_bfree) * block_size;
  info.available_bytes = static_cast<uint64_t>(vfs.f_bavail) * block_size;
  info.used_bytes = info.total_bytes >= free_bytes ? info.total_bytes - free_bytes : 0;

  if (info.total_bytes > 0) {
    info.usage_percent = (static_cast<double>(info.used_bytes) / static_cast<double>(info.total_bytes)) * 100.0;
  } else {
    info.usage_percent = 0.0;
  }

  try {
    info.device_id = static_cast<dev_t>(QueryDeviceId(path));
  } catch (const FilesystemQueryError&) {
    info.device_id = 0;
  }

  const MountEntry* entry = mounts.FindMountForPath(path);
  if (entry != nullptr) {
    info.mount_point = entry->target;
    info.fs_type = entry->fs_type;
    info.source = entry->source;
  } else {
    info.mount_point = path;
    info.fs_type = "unknown";
    info.source = "unknown";
  }

  return info;
}

}  // namespace dsd::fsutil
