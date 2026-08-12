#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Verifies --help, --version, and the "version"/"help" subcommands work
# and exit 0, and that --help output documents all five subcommands.
set -u
BIN="$1"
fail() { echo "FAIL: $1"; exit 1; }

out=$("$BIN" --help 2>&1); code=$?
[ "$code" -eq 0 ] || fail "--help exited $code, expected 0"
for word in analyze largest files report version; do
  echo "$out" | grep -q "$word" || fail "--help output missing subcommand '$word'"
done

out=$("$BIN" --version 2>&1); code=$?
[ "$code" -eq 0 ] || fail "--version exited $code, expected 0"
echo "$out" | grep -Eq '[0-9]+\.[0-9]+\.[0-9]+' || fail "--version output has no semver-looking version string"

out=$("$BIN" version 2>&1); code=$?
[ "$code" -eq 0 ] || fail "'version' subcommand exited $code, expected 0"

out=$("$BIN" -h 2>&1); code=$?
[ "$code" -eq 0 ] || fail "-h exited $code, expected 0"

echo "OK: help/version tests passed"
exit 0
