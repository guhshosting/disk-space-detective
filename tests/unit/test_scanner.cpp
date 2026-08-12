// SPDX-License-Identifier: MIT
#include "dsd/scanner/scanner.h"

#include <sched.h>
#include <sys/mount.h>
#include <unistd.h>

#include <fstream>

#include "fixture_utils.h"
#include "test_framework.h"

using dsd::scanner::ScanOptions;
using dsd::scanner::ScanResult;
using dsd::scanner::Scanner;
using dsd::testing::JoinPath;
using dsd::testing::MakeDir;
using dsd::testing::MakeHardlink;
using dsd::testing::MakeSparseFile;
using dsd::testing::MakeSymlink;
using dsd::testing::SetMode;
using dsd::testing::TempDir;
using dsd::testing::WriteFile;

TEST_CASE("Scanner: empty directory yields zero usage and no errors") {
  TempDir tmp;
  ScanOptions opts;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  REQUIRE(result.root != nullptr);
  CHECK(result.root->apparent_bytes == 0);
  CHECK(result.root->disk_bytes == 0);
  CHECK(result.root->file_count == 0);
  CHECK(result.root->subdir_count == 0);
  CHECK(result.permission_errors.empty());
}

TEST_CASE("Scanner: aggregates plain file sizes correctly") {
  TempDir tmp;
  WriteFile(JoinPath(tmp.path(), "a.txt"), 1000);
  WriteFile(JoinPath(tmp.path(), "b.txt"), 2000);
  MakeDir(JoinPath(tmp.path(), "sub"));
  WriteFile(JoinPath(tmp.path(), "sub/c.txt"), 3000);

  ScanOptions opts;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  CHECK(result.root->apparent_bytes == 6000);
  CHECK(result.root->file_count == 3);
  CHECK(result.root->subdir_count == 1);
  // disk_bytes is an unsigned total; just confirm it was populated with a
  // plausible, non-absurd value for a handful of small files.
  CHECK(result.root->disk_bytes < 10ULL * 1024 * 1024);
}

TEST_CASE("Scanner: retain_depth limits materialized tree but not aggregate totals") {
  TempDir tmp;
  MakeDir(JoinPath(tmp.path(), "a"));
  MakeDir(JoinPath(tmp.path(), "a/b"));
  MakeDir(JoinPath(tmp.path(), "a/b/c"));
  WriteFile(JoinPath(tmp.path(), "a/b/c/deep.bin"), 5000);

  ScanOptions opts;
  opts.retain_depth = 1;  // only direct children of root are materialized
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  // Aggregate total at the root must still include the deeply nested file.
  CHECK(result.root->apparent_bytes == 5000);
  REQUIRE(result.root->children.size() == 1);
  CHECK(result.root->children[0]->path == JoinPath(tmp.path(), "a"));
  // Depth-1 node itself should have no materialized grandchildren, since
  // retain_depth=1 only keeps nodes at depth <= 1.
  CHECK(result.root->children[0]->children.empty());
  // But its own aggregate total is still correct.
  CHECK(result.root->children[0]->apparent_bytes == 5000);
}

TEST_CASE("Scanner: symlinks are not followed by default") {
  TempDir tmp;
  MakeDir(JoinPath(tmp.path(), "real"));
  WriteFile(JoinPath(tmp.path(), "real/big.bin"), 50000);
  MakeSymlink(JoinPath(tmp.path(), "real"), JoinPath(tmp.path(), "link"));

  ScanOptions opts;
  opts.follow_symlinks = false;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  // "real" contributes 50000 bytes; "link" should contribute only its own
  // tiny symlink inode footprint, not the 50000 bytes again.
  CHECK(result.root->apparent_bytes >= 50000);
  CHECK(result.root->apparent_bytes < 50000 + 4096);
}

TEST_CASE("Scanner: --follow-symlinks opt-in traverses through symlinked directories") {
  TempDir tmp;
  MakeDir(JoinPath(tmp.path(), "real"));
  WriteFile(JoinPath(tmp.path(), "real/big.bin"), 50000);
  MakeSymlink(JoinPath(tmp.path(), "real"), JoinPath(tmp.path(), "link"));

  ScanOptions opts;
  opts.follow_symlinks = true;
  opts.retain_depth = 2;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  // One of {real, link} is followed first (whichever readdir() returns
  // first) and its content is counted; the second reference to the same
  // underlying inode is recognized as a cycle/duplicate and skipped. The
  // net apparent size must reflect the 50000-byte file exactly once, never
  // doubled to ~100000 and never dropped to near-zero.
  CHECK(result.root->apparent_bytes >= 50000);
  CHECK(result.root->apparent_bytes < 50000 + 8192);
}

TEST_CASE("Scanner: broken symlink with --follow-symlinks is reported, not fatal") {
  TempDir tmp;
  MakeSymlink(JoinPath(tmp.path(), "does-not-exist"), JoinPath(tmp.path(), "broken"));

  ScanOptions opts;
  opts.follow_symlinks = true;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  CHECK(!result.permission_errors.empty());
}

TEST_CASE("Scanner: permission-denied subdirectory is reported, not silently dropped") {
  if (::geteuid() == 0) {
    SKIP("running as root; permission checks are bypassed so this test is meaningless");
  }

  TempDir tmp;
  const std::string denied = JoinPath(tmp.path(), "denied");
  MakeDir(denied);
  WriteFile(JoinPath(denied, "secret.txt"), 999);
  SetMode(denied, 0);  // no read/execute permission

  ScanOptions opts;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  bool found = false;
  for (const auto& err : result.permission_errors) {
    if (err.path == denied) found = true;
  }
  CHECK(found);
  REQUIRE(result.root->children.size() == 1);
  CHECK(result.root->children[0]->permission_denied);

  SetMode(denied, 0755);  // restore so TempDir cleanup can remove it
}

TEST_CASE("Scanner: hardlinked files are counted once in aggregate totals") {
  TempDir tmp;
  const std::string original = JoinPath(tmp.path(), "original.bin");
  const std::string hardlink = JoinPath(tmp.path(), "hardlink.bin");
  WriteFile(original, 10000);
  MakeHardlink(original, hardlink);

  ScanOptions opts;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  // Both directory entries exist (file_count == 2) but the 10000 bytes of
  // shared data must only be counted once towards apparent/disk totals.
  CHECK(result.root->file_count == 2);
  CHECK(result.root->apparent_bytes == 10000);
}

TEST_CASE("Scanner: sparse files are detected via disk vs apparent size mismatch") {
  TempDir tmp;
  const std::string sparse_path = JoinPath(tmp.path(), "sparse.img");
  MakeSparseFile(sparse_path, 10ULL * 1024 * 1024);  // 10 MiB logical, no data written

  ScanOptions opts;
  opts.collect_large_files = true;
  opts.min_file_size_bytes = 0;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  REQUIRE(result.large_files.size() == 1);
  CHECK(result.large_files[0].apparent_bytes == 10ULL * 1024 * 1024);
  CHECK(result.large_files[0].disk_bytes < result.large_files[0].apparent_bytes);
  CHECK(result.large_files[0].is_sparse);
}

TEST_CASE("Scanner: min_file_size_bytes filters the large-files list") {
  TempDir tmp;
  WriteFile(JoinPath(tmp.path(), "small.bin"), 1000);
  WriteFile(JoinPath(tmp.path(), "big.bin"), 1000000);

  ScanOptions opts;
  opts.collect_large_files = true;
  opts.min_file_size_bytes = 500000;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  REQUIRE(result.large_files.size() == 1);
  CHECK(result.large_files[0].path == JoinPath(tmp.path(), "big.bin"));
}

TEST_CASE("Scanner: throws for a root path that does not exist") {
  Scanner scanner(ScanOptions{});
  bool threw = false;
  try {
    scanner.Scan("/this/path/should/not/exist/xyz123");
  } catch (const std::runtime_error&) {
    threw = true;
  }
  CHECK(threw);
}

namespace {

// Attempts to enter a private, unprivileged user+mount namespace and mount
// a fresh tmpfs at `mount_point`. Returns true on success. This lets the
// mount-boundary test exercise a genuinely different st_dev without
// requiring real root or modifying the host's mount table. If the
// environment disallows unprivileged user namespaces (common in some
// hardened containers/CI), this returns false and the caller should SKIP
// rather than fail.
bool TryMountPrivateTmpfs(const std::string& mount_point) {
  const uid_t uid = ::geteuid();
  const gid_t gid = ::getegid();

  if (::unshare(CLONE_NEWUSER | CLONE_NEWNS) != 0) return false;

  std::ofstream setgroups("/proc/self/setgroups");
  if (setgroups.is_open()) {
    setgroups << "deny";
    setgroups.close();
  }
  std::ofstream uid_map("/proc/self/uid_map");
  if (!uid_map.is_open()) return false;
  uid_map << "0 " << uid << " 1";
  uid_map.close();

  std::ofstream gid_map("/proc/self/gid_map");
  if (!gid_map.is_open()) return false;
  gid_map << "0 " << gid << " 1";
  gid_map.close();

  if (::mount("tmpfs", mount_point.c_str(), "tmpfs", 0, "size=16m") != 0) return false;
  return true;
}

}  // namespace

TEST_CASE("Scanner: does not cross filesystem boundaries by default") {
  TempDir tmp;
  const std::string mount_point = JoinPath(tmp.path(), "mnt");
  MakeDir(mount_point);

  if (!TryMountPrivateTmpfs(mount_point)) {
    SKIP("unprivileged user/mount namespaces unavailable in this environment");
  }

  WriteFile(JoinPath(mount_point, "on_other_fs.bin"), 123456);
  WriteFile(JoinPath(tmp.path(), "on_root_fs.bin"), 777);

  ScanOptions opts;
  opts.cross_filesystems = false;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  // The file inside the nested tmpfs mount must not be counted, and the
  // boundary must be explicitly recorded as skipped rather than silently
  // ignored.
  CHECK(result.root->apparent_bytes == 777);
  bool boundary_found = false;
  for (const auto& b : result.mount_boundaries) {
    if (b.path == mount_point && b.skipped) boundary_found = true;
  }
  CHECK(boundary_found);
  // A skipped mount boundary must never be materialized as a DirNode child
  // at all -- it should only exist in mount_boundaries, so that downstream
  // output code can never mistake "skipped" for "is_mount_boundary=true"
  // (that flag must mean "crossed", never "excluded"; see DirNode comment).
  bool skipped_child_materialized = false;
  for (const auto& child : result.root->children) {
    if (child->path == mount_point) skipped_child_materialized = true;
  }
  CHECK(!skipped_child_materialized);
  ::umount2(mount_point.c_str(), MNT_DETACH);
}

TEST_CASE("Scanner: --cross-filesystem explicitly descends into nested mounts") {
  TempDir tmp;
  const std::string mount_point = JoinPath(tmp.path(), "mnt");
  MakeDir(mount_point);

  if (!TryMountPrivateTmpfs(mount_point)) {
    SKIP("unprivileged user/mount namespaces unavailable in this environment");
  }

  WriteFile(JoinPath(mount_point, "on_other_fs.bin"), 123456);
  WriteFile(JoinPath(tmp.path(), "on_root_fs.bin"), 777);

  ScanOptions opts;
  opts.cross_filesystems = true;
  Scanner scanner(opts);
  ScanResult result = scanner.Scan(tmp.path());

  CHECK(result.root->apparent_bytes == 777 + 123456);
  bool boundary_found = false;
  for (const auto& b : result.mount_boundaries) {
    if (b.path == mount_point && !b.skipped) boundary_found = true;
  }
  CHECK(boundary_found);
  // When actually crossed, the mount point IS materialized as a DirNode
  // child and must be flagged is_mount_boundary=true so downstream output
  // (e.g. the text formatter's "largest directories" annotation) can
  // correctly describe it as crossed rather than skipped/excluded.
  bool crossed_child_flagged = false;
  for (const auto& child : result.root->children) {
    if (child->path == mount_point && child->is_mount_boundary) crossed_child_flagged = true;
  }
  CHECK(crossed_child_flagged);
  ::umount2(mount_point.c_str(), MNT_DETACH);
}
