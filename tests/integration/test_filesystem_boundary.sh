#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Verifies that analyzing a directory tree does not blindly cross into a
# separate mounted filesystem by default, and that --cross-filesystem
# explicitly opts into it. Requires the ability to create an unprivileged
# mount namespace and mount a private tmpfs; if that is not available in
# this environment (e.g. hardened container, disabled unprivileged user
# namespaces), the test SKIPs rather than reporting a false failure.
set -u
BIN="$1"
fail() { echo "FAIL: $1"; exit 1; }

if ! command -v unshare >/dev/null 2>&1; then
  echo "SKIP: 'unshare' utility not available in this environment"
  exit 0
fi

TMPDIR_FIXTURE=$(mktemp -d /tmp/dsd_it_fixture.XXXXXX) || fail "mktemp failed"
cleanup() { rm -rf "$TMPDIR_FIXTURE"; }
trap cleanup EXIT

mkdir -p "$TMPDIR_FIXTURE/mnt"
dd if=/dev/zero of="$TMPDIR_FIXTURE/on_root.bin" bs=1M count=1 status=none

# Run the entire check inside a private user+mount namespace so we can
# mount a throwaway tmpfs without touching the host's real mount table.
unshare --mount --user --map-root-user bash -c "
  set -e
  mount -t tmpfs -o size=16m tmpfs '$TMPDIR_FIXTURE/mnt' || exit 42
  dd if=/dev/zero of='$TMPDIR_FIXTURE/mnt/on_other_fs.bin' bs=1M count=8 status=none

  # Use 'largest' rather than 'analyze'/'report' here: those also run
  # system-wide category detection, which can hit permission-denied paths
  # unrelated to this fixture and return exit 3 (partial results),
  # confusing this specific boundary-behavior check.
  out=\$('$BIN' largest '$TMPDIR_FIXTURE' --depth 2 2>&1)
  echo \"\$out\" | grep -qi 'mnt' || { echo 'FAIL: default largest did not mention the nested mount at all'; exit 1; }
  echo \"\$out\" | grep -q 'on_other_fs' && { echo 'FAIL: default largest crossed into the nested mount without --cross-filesystem'; exit 1; }

  # 'files' does report individual filenames, so use it (with a low
  # min-size) to concretely prove --cross-filesystem actually descends into
  # the nested mount and finds the file that lives on it.
  out_cross=\$('$BIN' files '$TMPDIR_FIXTURE' --cross-filesystem --min-size 1 2>&1)
  echo \"\$out_cross\" | grep -q 'on_other_fs.bin' || { echo 'FAIL: --cross-filesystem did not find on_other_fs.bin on the nested mount'; exit 1; }

  out_nocross=\$('$BIN' files '$TMPDIR_FIXTURE' --min-size 1 2>&1)
  echo \"\$out_nocross\" | grep -q 'on_other_fs.bin' && { echo 'FAIL: default (no --cross-filesystem) files incorrectly found on_other_fs.bin on the nested mount'; exit 1; }

  # Explicit trailing success marker: the preceding statement is a
  # 'grep -q ... && {...}' that is EXPECTED to have grep find no match
  # (exit 1) on the success path, which would otherwise leak out as this
  # whole namespace script's exit status and produce a false failure.
  echo 'All in-namespace filesystem boundary checks passed.'
" 2>&1
rc=$?

if [ "$rc" -eq 42 ]; then
  echo "SKIP: could not mount a private tmpfs (unprivileged user/mount namespaces unavailable)"
  exit 0
fi
[ "$rc" -eq 0 ] || fail "filesystem boundary check failed inside the namespace (exit $rc)"

echo "OK: filesystem boundary tests passed"
exit 0
