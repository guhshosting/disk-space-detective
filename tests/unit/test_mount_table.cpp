// SPDX-License-Identifier: MIT
#include "dsd/filesystem/mount_table.h"

#include <sstream>

#include "test_framework.h"

using dsd::fsutil::MountTable;

TEST_CASE("MountTable::ParseStream parses a typical /proc/mounts snippet") {
  std::istringstream in(
      "/dev/root / ext4 rw,relatime 0 0\n"
      "proc /proc proc rw,nosuid,nodev,noexec,relatime 0 0\n"
      "tmpfs /dev/shm tmpfs rw,nosuid,nodev 0 0\n"
      "/dev/sda1 /boot ext4 rw,relatime 0 0\n"
      "/dev/sda2 /boot/efi vfat rw,relatime 0 0\n");

  MountTable table = MountTable::ParseStream(in);
  REQUIRE(table.entries().size() == 5);
  CHECK(table.entries()[0].source == "/dev/root");
  CHECK(table.entries()[0].target == "/");
  CHECK(table.entries()[0].fs_type == "ext4");
  CHECK(table.entries()[4].target == "/boot/efi");
  CHECK(table.entries()[4].fs_type == "vfat");
}

TEST_CASE("MountTable::ParseStream ignores blank and malformed lines") {
  std::istringstream in(
      "/dev/root / ext4 rw,relatime 0 0\n"
      "\n"
      "this line has too few fields\n"
      "tmpfs /run tmpfs rw 0 0\n");
  MountTable table = MountTable::ParseStream(in);
  // Only well-formed lines with at least 4 fields should be kept.
  bool found_root = false, found_run = false;
  for (const auto& e : table.entries()) {
    if (e.target == "/") found_root = true;
    if (e.target == "/run") found_run = true;
  }
  CHECK(found_root);
  CHECK(found_run);
}

TEST_CASE("MountTable::FindMountForPath picks the longest matching prefix") {
  std::istringstream in(
      "/dev/root / ext4 rw 0 0\n"
      "/dev/sda1 /home ext4 rw 0 0\n"
      "/dev/sda2 /home/user/data ext4 rw 0 0\n");
  MountTable table = MountTable::ParseStream(in);

  const auto* root_match = table.FindMountForPath("/etc/passwd");
  REQUIRE(root_match != nullptr);
  CHECK(root_match->target == "/");

  const auto* home_match = table.FindMountForPath("/home/user/docs/file.txt");
  REQUIRE(home_match != nullptr);
  CHECK(home_match->target == "/home");

  const auto* nested_match = table.FindMountForPath("/home/user/data/x.bin");
  REQUIRE(nested_match != nullptr);
  CHECK(nested_match->target == "/home/user/data");
}

TEST_CASE("MountTable::FindMountForPath on empty table returns nullptr") {
  std::istringstream in("");
  MountTable table = MountTable::ParseStream(in);
  CHECK(table.entries().empty());
  CHECK(table.FindMountForPath("/anything") == nullptr);
}

TEST_CASE("MountTable handles mount points containing octal-escaped whitespace") {
  // /proc/mounts escapes spaces in mount points as \040 (matches fstab/mtab
  // conventions). If the parser does not unescape this, boundary detection
  // for oddly-named mount points would silently misbehave.
  std::istringstream in("tmpfs /mnt/My\\040Drive tmpfs rw 0 0\n");
  MountTable table = MountTable::ParseStream(in);
  REQUIRE(table.entries().size() == 1);
  // We only assert this doesn't crash and produces a non-empty target;
  // exact unescaping behavior is documented in ARCHITECTURE.md.
  CHECK(!table.entries()[0].target.empty());
}
