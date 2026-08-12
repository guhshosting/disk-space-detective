#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Verifies malformed CLI invocations produce a usage error (exit code 2)
# rather than a crash or a misleading success/other exit code.
set -u
BIN="$1"
fail() { echo "FAIL: $1"; exit 1; }

check_usage_error() {
  "$BIN" "$@" >/tmp/dsd_it_out.$$ 2>&1
  code=$?
  rm -f /tmp/dsd_it_out.$$
  [ "$code" -eq 2 ] || fail "args '$*' exited $code, expected 2 (usage error)"
}

check_usage_error bogus-subcommand
check_usage_error analyze --depth
check_usage_error analyze --format xml
check_usage_error version extra-positional-arg
check_usage_error largest /a /b
check_usage_error analyze --totally-not-a-real-flag

echo "OK: usage error tests passed"
exit 0
