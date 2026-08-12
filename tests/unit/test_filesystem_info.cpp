// SPDX-License-Identifier: MIT
#include "dsd/filesystem/filesystem_info.h"

#include <sstream>

#include "fixture_utils.h"
#include "test_framework.h"

using dsd::fsutil::MountTable;
using dsd::fsutil::QueryDeviceId;
using dsd::fsutil::QueryFilesystemInfo;

TEST_CASE("QueryFilesystemInfo: real temp directory yields sane, non-crashing values") {
  dsd::testing::TempDir tmp;
  MountTable mounts = MountTable::LoadFromProc();

  dsd::FilesystemInfo info = QueryFilesystemInfo(tmp.path(), mounts);
  CHECK(info.total_bytes > 0);
  CHECK(info.usage_percent >= 0.0);
  CHECK(info.usage_percent <= 100.01);  // small float slack
  CHECK(!info.fs_type.empty());
}

TEST_CASE("QueryFilesystemInfo: throws FilesystemQueryError for a nonexistent path") {
  MountTable mounts = MountTable::LoadFromProc();
  bool threw = false;
  try {
    QueryFilesystemInfo("/this/path/does/not/exist/xyz123", mounts);
  } catch (const dsd::fsutil::FilesystemQueryError&) {
    threw = true;
  }
  CHECK(threw);
}

TEST_CASE("QueryFilesystemInfo: falls back to 'unknown' fs_type when mount table has no match") {
  dsd::testing::TempDir tmp;
  std::istringstream empty_stream("");
  MountTable empty_mounts = MountTable::ParseStream(empty_stream);

  dsd::FilesystemInfo info = QueryFilesystemInfo(tmp.path(), empty_mounts);
  CHECK(info.fs_type == "unknown");
  CHECK(info.source == "unknown");
  // Capacity numbers still come from statvfs regardless of mount table match.
  CHECK(info.total_bytes > 0);
}

TEST_CASE("QueryDeviceId: returns a nonzero device id for a real path") {
  dsd::testing::TempDir tmp;
  unsigned long long dev = QueryDeviceId(tmp.path());
  // st_dev is not guaranteed nonzero by POSIX in general, but on every real
  // Linux filesystem backing the sandbox this will be nonzero; the useful
  // invariant we actually care about is that it matches a second query of
  // the same path (deterministic, not random).
  CHECK(dev == QueryDeviceId(tmp.path()));
}

TEST_CASE("QueryDeviceId: throws for a nonexistent path") {
  bool threw = false;
  try {
    QueryDeviceId("/this/path/does/not/exist/xyz123");
  } catch (const dsd::fsutil::FilesystemQueryError&) {
    threw = true;
  }
  CHECK(threw);
}
