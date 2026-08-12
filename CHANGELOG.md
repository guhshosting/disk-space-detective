# Changelog

All notable changes to `disk-space-detective` are documented in this
file. Versioning follows [Semantic Versioning](https://semver.org/).

## [1.0.0] - 2026-08-12

Initial release.

### Added

- Core commands: `analyze`, `largest`, `files`, `report`, `version`,
  and `--help`.
- Native directory-tree scanner using `opendir`/`readdir`/`fstatat`
  with `dirfd`-relative lookups — no external command execution
  (`du`, `find`, etc. are never spawned).
- Filesystem mount-boundary detection via `/proc/mounts` and `st_dev`
  comparison. Mount points are not descended into by default; explicit
  opt-in via `--cross-filesystem`. Skipped boundaries are always
  reported (`mount_boundaries` with `skipped: true`), never silently
  dropped.
- Symlink safety: symlinks are never followed by default (only their
  own small inode size is counted); explicit opt-in via
  `--follow-symlinks`, with a `(dev, ino)`-keyed cycle guard to prevent
  infinite recursion and double-counting when following symlinks that
  form cycles.
- Hardlink deduplication: files with `st_nlink > 1` are only counted
  once toward aggregate disk usage, keyed on `(st_dev, st_ino)`.
- Sparse file detection: files whose on-disk block usage is
  significantly smaller than their apparent size are flagged
  `is_sparse`.
- Permission-denied handling: every directory or entry that could not
  be read is recorded explicitly with its path and OS error string,
  both in output and via exit code `3` ("partial results") — never
  silently dropped from totals.
- Deleted-but-open file detection via `/proc/<pid>/fd`, reporting PID,
  process name, size, and (only under `--verbose`) original path for
  files that have been unlinked but are still held open by a running
  process.
- Category detection (informational only, never acted upon): package
  manager caches (`apt`, `dnf`, `yum`, `pacman`), systemd journal,
  `/var/log`, `/tmp` and `/var/tmp`, container storage (Docker,
  containerd), Flatpak and Snap storage, desktop trash, thumbnail
  caches, browser caches (Chrome, Chromium, Firefox, Brave),
  `~/.cache`, and installed-but-not-running kernel packages.
- Conservative, read-only recommendation engine: every recommendation
  includes a human-readable explanation and a suggested (not executed)
  shell command hint; `implies_deletion` is always `false`.
- Output formats: `text` (default, with optional ANSI color,
  auto-disabled when stdout is not a terminal or `--no-color` is
  passed), `json` (fully structured, includes analyzer version,
  timestamp, hostname, filesystem info, and all findings), and
  `markdown`.
- Sensitive-filename redaction: the original path of a deleted-but-open
  file is omitted from text/markdown output and reported as `null` in
  JSON unless `--verbose` is explicitly passed.
- CLI flags: `--help`/`-h`, `--version`, `--verbose`/`-v`, `--quiet`/`-q`,
  `--no-color`, `--format text|json|markdown`, `--output FILE`,
  `--depth N`, `--min-size SIZE`, `--cross-filesystem`,
  `--follow-symlinks`.
- Documented, centralized exit codes: `0` (success), `1` (runtime
  error), `2` (usage error), `3` (partial results due to permission
  errors).
- Absolute read-only safety guarantee: the tool never deletes, moves,
  renames, or modifies any file or directory, never changes
  permissions or ownership, and never starts, stops, or restarts any
  process or service.
- Comprehensive automated unit test suite (fixture-based, independent
  of the real filesystem) and integration test suite (exercising the
  actual compiled binary, including real mount-namespace-based
  filesystem-boundary-crossing tests via `unshare`), with graceful
  skips when a required Linux feature is unavailable in the test
  environment.
- Debian and RPM packaging installing only `/usr/bin/disk-space-detective`
  and its man page — no daemon, no systemd unit.
