#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Verifies a permission-denied subdirectory is explicitly reported rather
# than silently omitted. Skipped when running as root, since root bypasses
# directory permission bits and the test would be meaningless.
set -u
BIN="$1"
fail() { echo "FAIL: $1"; exit 1; }

if [ "$(id -u)" -eq 0 ]; then
  echo "SKIP: running as root, permission checks are bypassed"
  exit 0
fi

TMPDIR_FIXTURE=$(mktemp -d /tmp/dsd_it_fixture.XXXXXX) || fail "mktemp failed"
cleanup() { chmod 755 "$TMPDIR_FIXTURE/denied" 2>/dev/null; rm -rf "$TMPDIR_FIXTURE"; }
trap cleanup EXIT

mkdir -p "$TMPDIR_FIXTURE/denied"
echo "secret" > "$TMPDIR_FIXTURE/denied/secret.txt"
chmod 000 "$TMPDIR_FIXTURE/denied"

out=$("$BIN" analyze "$TMPDIR_FIXTURE" 2>&1); code=$?
[ "$code" -eq 3 ] || fail "analyze on tree with permission error exited $code, expected 3 (partial results)"
echo "$out" | grep -q "Permission" || fail "output does not mention the permission error at all"
echo "$out" | grep -q "$TMPDIR_FIXTURE/denied" || fail "output does not name the specific denied path"

echo "OK: permission-denied test passed"
exit 0
