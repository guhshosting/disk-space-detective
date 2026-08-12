// SPDX-License-Identifier: MIT
// Gathers capacity/usage information for the filesystem containing a given
// path, using statvfs(2) for the numbers and /proc/mounts for fstype/source.
#pragma once

#include <stdexcept>
#include <string>

#include "dsd/filesystem/mount_table.h"
#include "dsd/types.h"

namespace dsd::fsutil {

// Thrown when statvfs()/stat() fail for a path (e.g. it does not exist).
class FilesystemQueryError : public std::runtime_error {
 public:
  explicit FilesystemQueryError(const std::string& what) : std::runtime_error(what) {}
};

// Queries statvfs(2) for `path` and cross-references `mounts` to fill in the
// filesystem type / source / mount point. `mounts` is passed in explicitly
// (rather than re-read internally) so this function is easy to unit test
// with a synthetic mount table.
FilesystemInfo QueryFilesystemInfo(const std::string& path, const MountTable& mounts);

// Returns the device id (st_dev) for a path, or throws FilesystemQueryError.
// Exposed separately because scanning logic needs it frequently and it is
// cheaper than a full statvfs() call.
unsigned long long QueryDeviceId(const std::string& path);

}  // namespace dsd::fsutil
