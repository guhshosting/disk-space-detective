# Disk Space Detective

A read-only Linux command-line utility that investigates *where your disk
space actually went* — beyond what `du` tells you. It scans directory
trees, correctly handles filesystem mount boundaries, symlinks, hardlinks,
and sparse files, finds files that are deleted but still held open by a
running process, detects common space-wasters (package caches, logs,
container/Flatpak/Snap storage, browser caches, trash, old kernels, and
more), and produces conservative cleanup **recommendations only**.

Disk Space Detective **never deletes, moves, renames, or modifies
anything** — not a file, not a permission bit, not a service. It only
reads and reports.

## Safety philosophy

This is the single most important property of the tool, so it is stated
plainly:

- **Strictly read-only.** The binary never calls `unlink`, `rename`,
  `truncate`, `chmod`/`chown`, and never shells out to a package manager,
  `systemctl`, `journalctl --vacuum-*`, a container runtime's prune
  command, or anything else that changes system state.
- **Recommendations, never actions.** Every finding in `categories` and
  `recommendations` is a description plus a *suggested command for you to
  run yourself* (`command_hint`) — the tool does not execute it.
- **No recommendation ever implies deletion is safe** unless it is
  genuinely, structurally known to be regenerable (e.g. a thumbnail
  cache). Even those recommendations phrase things as "review before
  removing," not "safe to delete."
- **Permission errors are always reported, never silently swallowed.**
  If a directory can't be read, that fact is surfaced explicitly in the
  output and reflected in the exit code, instead of being dropped from
  totals without comment.
- **No telemetry, no network access, no daemon/service, no GUI/TUI.**
  Everything happens in one local, offline process invocation.

## Features

- `analyze` — a concise overview of filesystem usage, the largest
  top-level directories, and any prominent space-consumer categories.
- `largest` — the largest directories under a path, to a configurable
  depth.
- `files` — individual files at or above a size threshold.
- `report` — the full picture: filesystem stats, largest directories and
  files, detected mount boundaries, permission errors, space-waster
  categories, deleted-but-open files, and recommendations.
- `version` — print version information.

### Filesystem mount boundaries

By default the scanner **does not cross into other mounted filesystems**
(bind mounts, tmpfs, other disks mounted under the scanned path, network
mounts, etc.) — matching the safe, predictable behavior users expect from
a disk-usage tool. Each boundary encountered is explicitly reported in a
"Filesystem Boundaries" section / `mount_boundaries` JSON array, whether
or not it was crossed. Pass `--cross-filesystem` to opt in to traversing
into nested mounts.

### Symlinks

Symlinks are **not followed by default** — a symlinked directory is
treated as a leaf (its own inode size is counted, not its target's
contents), which avoids double-counting and infinite cycles through
symlink loops. Pass `--follow-symlinks` to opt in. When enabled, a
cycle guard (keyed on device+inode) ensures each real directory is only
counted once even if reachable via multiple symlink paths; if a second
path reaches an already-visited directory, it is excluded from the
*materialized tree* to prevent double counting (see
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the exact, intentional
semantics of this edge case).

### Hardlinks

Files with a link count greater than 1 are deduplicated by
`(device, inode)` — a file hardlinked to itself elsewhere in the same
scanned tree is only counted once in aggregate totals, so total usage
figures are not inflated by hardlinks.

### Sparse files

Files are inspected using both `st_size` (apparent size) and
`st_blocks * 512` (actual disk allocation). When actual allocation is
substantially smaller than the apparent size, the file is flagged as
sparse in the `files` output and JSON, so a 10 GiB sparse file that only
occupies 4 KiB on disk isn't mistaken for a genuine 10 GiB space
consumer.

### Deleted-but-open files

Space "held hostage" by a process that deleted a file but kept its file
descriptor open (common with log files and crashed daemons) is invisible
to `du` but still consumes real disk space until the process exits.
Disk Space Detective walks `/proc/<pid>/fd/*` looking for symlinks whose
target contains ` (deleted)`, and reports each one together with the
holding PID, process name, and file size — again, purely as information;
nothing is closed, killed, or removed.

### Category detection (never acted upon)

The following common space-wasters are detected and reported, each with
a conservative, human-actionable command hint — never executed
automatically:

| Category | What it looks for |
|---|---|
| `apt_cache`, `dnf_cache`, `yum_cache`, `pacman_cache` | Package manager download/cache directories |
| `systemd_journal` | `/var/log/journal` |
| `var_log` | `/var/log` |
| `tmp`, `var_tmp` | `/tmp`, `/var/tmp` |
| `docker`, `containerd` | Container runtime storage |
| `flatpak_system`, `flatpak_user` | Flatpak runtime/app storage |
| `snap_system`, `snap_user` | Snap revisions and per-app data |
| `trash` | Desktop trash/recycle bin |
| `thumbnails` | `~/.cache/thumbnails` |
| `browser_cache_{chrome,chromium,firefox,brave}` | Browser cache directories |
| `user_cache` | General `~/.cache` |
| `old_kernels` | Installed kernel packages other than the running one (always `Info` severity, reported for awareness only — never assumed to be safe to remove without checking your bootloader configuration) |

### Permission-denied handling

Every directory that could not be opened or read is recorded with its
path and the OS error string, both in text/Markdown output and the
`permission_errors` JSON array — never silently excluded from totals.
When any permission error occurs, the process exits with code `3`
(partial results) rather than `0`, so scripts can detect that the
reported numbers are a lower bound.

## Requirements

- Linux (uses `/proc`, `statvfs`, and Linux-specific `stat` fields —
  will not build or run correctly on other platforms).
- A C++17 compiler (developed and tested with GCC 15).
- CMake ≥ 3.16.
- No external library dependencies beyond the C++ standard library and
  POSIX/Linux system headers.

## Building

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

The resulting binary is at `build/src/disk-space-detective`.

Build options:

| Option | Default | Purpose |
|---|---|---|
| `DSD_BUILD_TESTS` | `ON` | Build the unit + integration test suite |
| `DSD_WARNINGS_AS_ERRORS` | `OFF` | Turn on `-Werror` in addition to `-Wall -Wextra -Wpedantic` (always on) |

To install system-wide:

```sh
sudo cmake --install build
```

This installs only `/usr/bin/disk-space-detective` and the man page — no
services, no config files, no daemons.

## Usage

```
disk-space-detective <command> [PATH] [options]
```

### Commands

| Command | Description |
|---|---|
| `analyze [PATH]` | Concise usage overview with warnings (default `PATH`: `/`) |
| `largest [PATH]` | Largest directories under `PATH` |
| `files [PATH]` | Largest individual files under `PATH` |
| `report [PATH]` | Full report: filesystem, directories, files, categories, deleted-open files, recommendations |
| `version` | Print version information |

### Options

| Flag | Description |
|---|---|
| `--depth N` | Directory levels to report (default: 1 for `analyze`/`largest`, 2 for `report`) |
| `--min-size SIZE` | Minimum file size to report, e.g. `500M`, `1G`, `2GiB` (default: 100M for `files`) |
| `--cross-filesystem` | Traverse into mounted filesystems instead of stopping at boundaries |
| `--follow-symlinks` | Follow symbolic links to directories (off by default; cycle-safe) |
| `--format FORMAT` | Output format: `text` (default), `json`, or `markdown` |
| `--output FILE` | Write output to `FILE` instead of stdout |
| `--verbose`, `-v` | Include additional detail, including deleted-open-file paths (redacted by default in text, markdown, and JSON) |
| `--quiet`, `-q` | Suppress the banner/header lines |
| `--no-color` | Disable ANSI colors (also auto-disabled whenever stdout is not a terminal) |
| `--version` | Print version information |
| `--help`, `-h` | Show help text |

### Examples

```sh
disk-space-detective analyze
disk-space-detective largest /var --depth 2
disk-space-detective files /home --min-size 1G
disk-space-detective report / --format json --output report.json
disk-space-detective largest / --cross-filesystem --depth 2
```

## JSON output example

`disk-space-detective report /tmp --format json --min-size 1M` produces
fully structured JSON (never embedded text blobs):

```json
{
  "analyzer": {"name": "disk-space-detective", "version": "1.0.0"},
  "generated_at": "2026-08-12T12:34:42Z",
  "hostname": "space-sandbox",
  "requested_path": "/tmp",
  "crossed_filesystems": false,
  "followed_symlinks": false,
  "filesystem": {
    "mount_point": "/",
    "filesystem_type": "ext4",
    "source": "/dev/root",
    "total_bytes": 21127974912,
    "used_bytes": 10437181440,
    "available_bytes": 10459680768,
    "usage_percent": 49.40
  },
  "related_filesystems": [],
  "largest_directories": [
    {
      "path": "/tmp/example",
      "apparent_bytes": 5242880,
      "disk_bytes": 5242880,
      "file_count": 2,
      "subdir_count": 0,
      "is_separate_filesystem": false,
      "truncated_by_permissions": false
    }
  ],
  "largest_files": [],
  "mount_boundaries": [],
  "permission_errors": [
    {"path": "/var/log/private", "reason": "Permission denied"}
  ],
  "categories": [
    {
      "id": "user_cache",
      "label": "User cache directory (~/.cache)",
      "path": "/home/user/.cache",
      "disk_bytes": 694431744,
      "exists": true,
      "measured": true,
      "severity": "INFO"
    }
  ],
  "deleted_open_files": {"attempted": true, "limited": true, "files": []},
  "recommendations": [
    {
      "title": "Review your user cache directory",
      "detail": "User cache directory (~/.cache) is using 662.3 MiB at /home/user/.cache. Most subdirectories here are regenerable application caches, but review before removing. No files were modified by this analysis.",
      "command_hint": "du -sh ~/.cache/*",
      "severity": "INFO",
      "implies_deletion": false
    }
  ],
  "overall_severity": "INFO"
}
```

By default, the `original_path` field for each deleted-open file is
redacted to `null` in JSON output (and simply omitted from text/markdown
tables) unless `--verbose` is passed, to avoid incidentally exposing
sensitive paths (e.g. a deleted log containing usernames) in copy-pasted
output. PID, process name, and size are always included in every format
regardless of `--verbose`, since they are needed to identify and reclaim
the held space.

## Exit codes

| Code | Meaning |
|---|---|
| `0` | Success — full read access throughout |
| `1` | Runtime error (invalid path, I/O failure) |
| `2` | Usage error (invalid command-line arguments) |
| `3` | Success, but some paths could not be read (partial results — reported sizes may be understated) |

## Limitations

- Linux-only. It will refuse to configure/build on non-Linux platforms
  (enforced in `CMakeLists.txt`).
- Requires read (and directory-execute) permission to see into a
  directory; without root, some system paths will always show up as
  permission errors (this is reported, not hidden).
- Deleted-but-open file detection can only see processes whose `/proc/<pid>/fd`
  you have permission to read; as an unprivileged user this is limited to
  your own processes. This is reported via the `limited` flag in
  `deleted_open_files` rather than silently under-reporting.
- Category detection uses well-known, common paths (e.g. `~/.cache`,
  `/var/log`, `/var/lib/docker`) — it cannot discover truly custom or
  relocated storage locations.
- `old_kernels` detection lists installed kernel packages other than the
  currently running one; it does not know whether your bootloader
  configuration still references them, so removal decisions are left
  entirely to you.

## Development and testing

Build with tests enabled (the default) and run the full suite:

```sh
cmake -S . -B build -DDSD_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

This runs two kinds of tests:

1. **Unit tests** (`tests/unit/`) — a single `dsd_unit_tests` binary
   covering byte formatting, mount-table parsing, path utilities,
   filesystem info queries, the scanner (aggregation, depth limiting,
   symlink default/opt-in behavior, permission-denied handling, hardlink
   dedup, sparse-file detection, min-size filtering, and real
   filesystem-boundary-crossing behavior verified with an unprivileged
   mount namespace), the recommendation engine, and both the JSON and
   Markdown formatters. These use temporary directories and fixtures —
   they never depend on or modify the real filesystem's actual content,
   and any check that requires a Linux-specific feature unavailable in
   the current sandbox (e.g. unprivileged user/mount namespaces) will
   `SKIP` rather than report a false failure.
2. **Integration tests** (`tests/integration/*.sh`) — shell scripts that
   invoke the actual compiled binary: `--help`/`--version`, usage-error
   handling, `analyze`/`largest`/`files` against real fixture trees,
   JSON/Markdown structural validation, permission-denied handling,
   symlink behavior, and filesystem-boundary crossing (again via an
   unprivileged mount namespace, with a graceful `SKIP` if that
   capability is unavailable).

To confirm the zero-warnings build:

```sh
cmake -S . -B build_werror -DDSD_WARNINGS_AS_ERRORS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build_werror -j"$(nproc)"
```

Static analysis with [cppcheck](https://cppcheck.sourceforge.io/):

```sh
cppcheck --enable=warning,style,performance,portability --std=c++17 \
  --language=c++ --suppress=missingIncludeSystem -Iinclude src/ include/
```

## Architecture

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for a detailed
description of the scanning engine, symlink/mount-boundary/permission
handling, the analysis and recommendation pipeline, output formatting,
and security considerations.

## License

MIT. See [LICENSE](LICENSE).
