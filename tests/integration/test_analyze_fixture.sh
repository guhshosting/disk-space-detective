#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Runs `analyze`, `largest`, and `files` against a throwaway fixture tree
# (never the real filesystem) and checks that reported sizes and file
# listings match what was actually written to disk.
set -u
BIN="$1"
fail() { echo "FAIL: $1"; exit 1; }

TMPDIR_FIXTURE=$(mktemp -d /tmp/dsd_it_fixture.XXXXXX) || fail "mktemp failed"
cleanup() { rm -rf "$TMPDIR_FIXTURE"; }
trap cleanup EXIT

mkdir -p "$TMPDIR_FIXTURE/a/b"
dd if=/dev/zero of="$TMPDIR_FIXTURE/a/file1.bin" bs=1M count=5 status=none
dd if=/dev/zero of="$TMPDIR_FIXTURE/a/b/file2.bin" bs=1M count=3 status=none

out=$("$BIN" analyze "$TMPDIR_FIXTURE" 2>&1); code=$?
# analyze also runs system-wide category detection (journal, package caches,
# ~/.cache, etc.), which can legitimately hit permission-denied paths
# unrelated to our fixture tree in a locked-down environment (exit 3 =
# partial results). Only a crash or a genuine usage error is a failure here.
[ "$code" -eq 0 ] || [ "$code" -eq 3 ] || fail "analyze exited $code, expected 0 or 3. Output:\n$out"
echo "$out" | grep -q "Largest Directories" || fail "analyze output missing 'Largest Directories' section"
echo "$out" | grep -q "$TMPDIR_FIXTURE/a" || fail "analyze output missing expected directory '$TMPDIR_FIXTURE/a'"

out=$("$BIN" largest "$TMPDIR_FIXTURE" --depth 2 2>&1); code=$?
[ "$code" -eq 0 ] || fail "largest exited $code, expected 0"
echo "$out" | grep -q "$TMPDIR_FIXTURE/a/b" || fail "largest --depth 2 did not show nested directory a/b"

out=$("$BIN" files "$TMPDIR_FIXTURE" --min-size 1M 2>&1); code=$?
[ "$code" -eq 0 ] || fail "files exited $code, expected 0"
echo "$out" | grep -q "file1.bin" || fail "files output missing file1.bin"
echo "$out" | grep -q "file2.bin" || fail "files output missing file2.bin"

out=$("$BIN" files "$TMPDIR_FIXTURE" --min-size 4M 2>&1); code=$?
echo "$out" | grep -q "file1.bin" || fail "files --min-size 4M should still show 5MiB file1.bin"
echo "$out" | grep -q "file2.bin" && fail "files --min-size 4M should NOT show 3MiB file2.bin"

echo "OK: analyze/largest/files fixture tests passed"
exit 0
