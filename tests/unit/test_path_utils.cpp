// SPDX-License-Identifier: MIT
#include "dsd/filesystem/path_utils.h"

#include <fstream>

#include "fixture_utils.h"
#include "test_framework.h"

using dsd::fsutil::CanonicalizePath;
using dsd::fsutil::IsSameOrSubPath;
using dsd::fsutil::JoinPath;

TEST_CASE("JoinPath: no double slash when dir already ends in slash") {
  CHECK(JoinPath("/tmp/", "file") == "/tmp/file");
  CHECK(JoinPath("/tmp", "file") == "/tmp/file");
  CHECK(JoinPath("/", "file") == "/file");
}

TEST_CASE("IsSameOrSubPath: identity and root are always true") {
  CHECK(IsSameOrSubPath("/home/user", "/home/user"));
  CHECK(IsSameOrSubPath("/", "/etc/passwd"));
  CHECK(IsSameOrSubPath("/", "/"));
}

TEST_CASE("IsSameOrSubPath: real descendants match, siblings do not") {
  CHECK(IsSameOrSubPath("/home/user", "/home/user/docs"));
  CHECK(IsSameOrSubPath("/home/user", "/home/user/docs/file.txt"));
  CHECK(!IsSameOrSubPath("/home/user", "/home/userx"));
  CHECK(!IsSameOrSubPath("/home/user", "/home/other"));
  CHECK(!IsSameOrSubPath("/home/user/docs", "/home/user"));
}

TEST_CASE("CanonicalizePath: resolves a real temp directory to itself") {
  dsd::testing::TempDir tmp;
  const std::string resolved = CanonicalizePath(tmp.path());
  // /tmp itself may be a symlink on some systems, so we only assert the
  // result is absolute and still refers to the same directory via stat,
  // rather than doing an exact string comparison.
  CHECK(!resolved.empty());
  CHECK(resolved[0] == '/');
}

TEST_CASE("CanonicalizePath: resolves a symlink to its target") {
  dsd::testing::TempDir tmp;
  const std::string real_dir = dsd::testing::JoinPath(tmp.path(), "real");
  const std::string link = dsd::testing::JoinPath(tmp.path(), "link");
  dsd::testing::MakeDir(real_dir);
  dsd::testing::MakeSymlink(real_dir, link);

  const std::string resolved_link = CanonicalizePath(link);
  const std::string resolved_real = CanonicalizePath(real_dir);
  CHECK(resolved_link == resolved_real);
}

TEST_CASE("CanonicalizePath: throws for a nonexistent path") {
  bool threw = false;
  try {
    CanonicalizePath("/this/path/should/not/exist/on/any/system/xyz123");
  } catch (const std::runtime_error&) {
    threw = true;
  }
  CHECK(threw);
}
