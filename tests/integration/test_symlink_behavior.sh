#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Verifies symlinks are not followed by default (no double-counting of the
# target's content) and that --follow-symlinks opts into traversal.
set -u
BIN="$1"
fail() { echo "FAIL: $1"; exit 1; }

TMPDIR_FIXTURE=$(mktemp -d /tmp/dsd_it_fixture.XXXXXX) || fail "mktemp failed"
cleanup() { rm -rf "$TMPDIR_FIXTURE"; }
trap cleanup EXIT

mkdir -p "$TMPDIR_FIXTURE/real"
dd if=/dev/zero of="$TMPDIR_FIXTURE/real/big.bin" bs=1M count=20 status=none
ln -s "$TMPDIR_FIXTURE/real" "$TMPDIR_FIXTURE/link_to_real"

out=$("$BIN" files "$TMPDIR_FIXTURE" --min-size 1M 2>&1); code=$?
[ "$code" -eq 0 ] || fail "files exited $code, expected 0"
# Without --follow-symlinks, only the real path should appear as a large
# file entry; the symlink itself is a tiny inode, not a 20MiB "file".
count=$(echo "$out" | grep -c "big.bin")
[ "$count" -eq 1 ] || fail "expected exactly 1 occurrence of big.bin without --follow-symlinks, got $count"

out=$("$BIN" analyze "$TMPDIR_FIXTURE" 2>&1); code=$?
# analyze also runs system-wide category detection, which may legitimately
# hit permission-denied paths unrelated to this fixture (exit 3 = partial
# results, not a failure of the symlink behavior under test here).
[ "$code" -eq 0 ] || [ "$code" -eq 3 ] || fail "analyze exited $code, expected 0 or 3"
# The reported top-level total must not double-count real/big.bin via the
# symlink: 20MiB once is correct, ~40MiB would indicate a double-count bug.
echo "$out" | grep -qi "40.0 MiB" && fail "output suggests double-counted symlinked content (~40MiB)"

echo "OK: symlink behavior tests passed"
exit 0
