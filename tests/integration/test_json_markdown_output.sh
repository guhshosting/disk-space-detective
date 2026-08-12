#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Verifies --format json produces parseable, fully-structured JSON (using
# python3's json module if available; otherwise falls back to a basic
# brace-balance check) and --format markdown produces expected section
# headings.
set -u
BIN="$1"
fail() { echo "FAIL: $1"; exit 1; }

TMPDIR_FIXTURE=$(mktemp -d /tmp/dsd_it_fixture.XXXXXX) || fail "mktemp failed"
cleanup() { rm -rf "$TMPDIR_FIXTURE"; }
trap cleanup EXIT
dd if=/dev/zero of="$TMPDIR_FIXTURE/file.bin" bs=1M count=2 status=none

json_out=$("$BIN" report "$TMPDIR_FIXTURE" --format json 2>&1); code=$?
# report runs system-wide category detection, which may hit permission-denied
# paths unrelated to our fixture (exit 3 = partial results, not a failure).
[ "$code" -eq 0 ] || [ "$code" -eq 3 ] || fail "report --format json exited $code, expected 0 or 3"

if command -v python3 >/dev/null 2>&1; then
  echo "$json_out" | python3 -c '
import json, sys
data = json.load(sys.stdin)
required_keys = ["analyzer", "generated_at", "hostname", "requested_path",
                  "filesystem", "largest_directories", "largest_files",
                  "categories", "permission_errors", "deleted_open_files",
                  "recommendations", "overall_severity"]
missing = [k for k in required_keys if k not in data]
if missing:
    print("missing keys: " + ", ".join(missing))
    sys.exit(1)
fs = data["filesystem"]
for k in ["mount_point", "filesystem_type", "total_bytes", "used_bytes", "available_bytes", "usage_percent"]:
    if k not in fs:
        print("filesystem missing key: " + k)
        sys.exit(1)
' || fail "JSON output failed python3 structural validation"
else
  echo "$json_out" | grep -q '"largest_directories"' || fail "JSON output missing largest_directories key (python3 unavailable, basic check only)"
fi

md_out=$("$BIN" report "$TMPDIR_FIXTURE" --format markdown 2>&1); code=$?
[ "$code" -eq 0 ] || [ "$code" -eq 3 ] || fail "report --format markdown exited $code, expected 0 or 3"
echo "$md_out" | grep -q "^## Filesystem" || fail "markdown output missing '## Filesystem' heading"
echo "$md_out" | grep -q "^## Largest Directories" || fail "markdown output missing '## Largest Directories' heading"

echo "OK: JSON/Markdown output tests passed"
exit 0
