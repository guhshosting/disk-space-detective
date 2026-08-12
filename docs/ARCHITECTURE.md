# Architecture

This document describes how `disk-space-detective` is put together
internally: the scanning engine, the safety invariants around mount
boundaries and symlinks, the analysis and recommendation layers, output
formatting, and the security considerations that shape all of it.

It is aimed at contributors and reviewers who want to understand *why*
the code is structured the way it is, not just *what* it does. For
user-facing behavior (flags, output formats, exit codes), see
[README.md](../README.md).

## Layering overview

```
main.cpp
  -> cli::CliApp            (src/cli/cli_app.cpp)
       -> cli::ParseArgs     (src/cli/args.cpp)          - argv -> structured options
       -> analysis::RunAnalysis (src/analysis/analyzer.cpp)
            -> scanner::Scanner            (src/scanner/scanner.cpp)
            -> fsutil::MountTable           (src/filesystem/mount_table.cpp)
            -> fsutil::FilesystemInfo       (src/filesystem/filesystem_info.cpp)
            -> analysis::DetectCategories   (src/analysis/category_detector.cpp)
            -> scanner::ScanDeletedOpenFiles (src/scanner/deleted_open_files.cpp)
            -> recommendations::BuildRecommendations (src/recommendations/recommendation_engine.cpp)
       -> output::FormatResult              (src/output/{text,json,markdown}_formatter.cpp)
```

Each layer only depends on the layers below it, never sideways or
upward. In particular:

- The **scanner** knows nothing about categories, recommendations, or
  output formats. It produces a `ScanResult` (a tree of `DirNode`s plus
  flat lists of large files, permission errors, and mount boundaries)
  and nothing else.
- The **analyzer** is the only component that calls into the scanner,
  mount table, category detector, and deleted-open-file scanner. It is
  the single place that assembles a `dsd::AnalysisResult` — the one data
  structure that everything downstream (formatters) consumes.
- **Output formatters** are pure functions from `AnalysisResult` to a
  string. They perform no filesystem I/O and cannot influence what was
  scanned.

This means the entire safety story (read-only, mount-boundary-respecting,
symlink-safe) is enforced in one place — the scanner — and every command
(`analyze`, `largest`, `files`, `report`) goes through the same code path
with different `AnalysisOptions`/`ScanOptions`, rather than each
subcommand having its own bespoke traversal logic that could drift out
of sync with the safety guarantees.

## Scanning engine

`dsd::scanner::Scanner::Scan()` (in `src/scanner/scanner.cpp`) performs a
single depth-first traversal of the directory tree rooted at the
requested path, using `opendir`/`readdir`/`fstatat` with `dirfd` so that
child lookups are relative to an already-open directory file descriptor
rather than re-resolving the full path from `/` on every entry. This
avoids both the performance cost and the TOCTOU risk of repeatedly
building and `stat`-ing absolute path strings.

Every directory is visited exactly once (subject to the cycle-guard
described below), and the tree is walked bottom-up: a directory's
`apparent_bytes`/`disk_bytes`/`file_count`/`subdir_count` are only known
once all of its children have returned, and are then folded into the
parent as the recursive call unwinds. There is no second pass and no
re-scanning — `analyze`, `largest`, `files`, and `report` all differ only
in which parts of the single resulting `ScanResult` they choose to
render, not in how many times the filesystem is walked.

### Bounded memory: retained tree depth vs. aggregate totals

Materializing a `DirNode` for every directory on a large filesystem would
make memory proportional to the number of directories on disk. Instead,
`ScanOptions::retain_depth` bounds how many levels of the tree are kept
as actual `DirNode` objects with children; below that depth, a
directory's usage is still fully counted into its ancestors' aggregate
totals, but no node object is allocated for it. This keeps memory
roughly proportional to "number of directories near the surface, up to
`retain_depth`", independent of how many files or subdirectories exist
further down. `--depth N` (CLI) maps directly to `retain_depth`.

### Hardlink deduplication

Every regular file with `st_nlink > 1` is deduplicated using a
`(st_dev, st_ino)` key inserted into `seen_hardlinks_` (an
`unordered_set`) the first time it is encountered. Subsequent references
to the same inode (via a second hardlink elsewhere in the tree) still
increment `file_count` for the directory they appear in — so directory
entry counts stay accurate — but their `apparent_bytes`/`disk_bytes` are
not added a second time to any total. This means aggregate disk usage
figures reflect actual disk consumption, not multiplied-by-link-count
apparent usage.

### Sparse file detection

A file is flagged `is_sparse` when its actual disk usage (`st_blocks *
512`) is smaller than its apparent size (`st_size`) by more than a small
tolerance (`kSparseSlackBytes = 4096`, chosen to avoid false positives
from filesystem block-alignment rounding on ordinary small files). Sparse
files are only collected into the `large_files` list (used by the
`files` and `report` commands); the scanner does not attempt to enumerate
sparse regions or holes — that level of detail is not needed to warn a
user that "this file looks big but isn't really."

### Mount-boundary handling

**Invariant**: `DirNode::is_mount_boundary == true` can *only* occur when
`--cross-filesystem` was in effect for that directory. A boundary that
was *skipped* (the default behavior) is never materialized as a
`DirNode` child at all — it is recorded exclusively as an entry in
`ScanResult::mount_boundaries` with `skipped = true`, and the parent
directory's own `subdir_count` is incremented so it isn't silently
missing from the count, but no child node, and therefore no
`DirectoryUsage::is_separate_filesystem = true` entry, is ever produced
for it in the retained tree or in `largest_directories` JSON output.

Concretely, in `Scanner::ScanDirectory`:

```cpp
if (crosses && !options_.cross_filesystems) {
  // Record as a skipped boundary. No DirNode is created. No recursion.
  result.mount_boundaries.push_back({child_path, "(different filesystem)", /*skipped=*/true});
  node->subdir_count += 1;
  continue;
}
if (crosses) {
  // --cross-filesystem was passed: record as crossed (not skipped) and
  // recurse. The resulting child DirNode is later flagged
  // is_mount_boundary = true when retained.
  result.mount_boundaries.push_back({child_path, "(different filesystem)", /*skipped=*/false});
}
```

The practical consequence for anyone reading output: **`is_mount_boundary`
(text: the `*` annotation; JSON: `is_separate_filesystem`) never means
"this directory's contents were excluded."** If you see that flag, the
directory's contents *were* traversed and *are* included in the reported
totals, precisely because `--cross-filesystem` was specified for that
run. To find out what was *excluded*, look at `mount_boundaries` /
`ScanResult::mount_boundaries` with `skipped: true` — those are mount
points that exist under the requested path but were not descended into.
This distinction was tightened during development after a related
`text_formatter` bug (see "Known-fixed issues" below) produced a
misleading annotation; the invariant above is what the fix, and the
regression tests in `tests/unit/test_scanner.cpp`, now lock in.

Filesystem identity for boundary detection uses `st_dev` from `lstat`,
compared against the `st_dev` recorded for the scan root (or, when
`--cross-filesystem` is active, against the `st_dev` of the mount being
descended into) — not path prefix matching against `/proc/mounts` — so
bind mounts and nested mounts are detected correctly regardless of how
they're named.

### Symlink handling

By default (`--follow-symlinks` not passed), a symlink is never resolved
to its target for traversal purposes: only the symlink inode's own small
size (`lstat` result, not the target's) is added to the containing
directory's totals, and `file_count` is incremented once for the link
itself. This is unconditional and applies to symlinks to both files and
directories — the scanner never even calls `stat()` (following) on a
symlink unless `--follow-symlinks` is set, so there is no way for a
default run to be misled by, or accidentally traverse into, a symlink
target outside the requested tree (including one that points at a
different filesystem or outside the filesystem entirely, e.g. a
dangling or adversarial symlink).

When `--follow-symlinks` is passed, a symlinked directory is resolved and
descended into like any other directory, subject to the same
mount-boundary rule above (a symlink that resolves to a directory on a
different filesystem is still subject to `--cross-filesystem`).

**Cycle guard and a known, intentional display-only edge case.** Symlink
following introduces the possibility of cycles (a symlink pointing back
at an ancestor, or two symlinks pointing at each other). This is guarded
by `visited_dirs_`, an `unordered_set` of `(st_dev, st_ino)` keyed on
each directory actually descended into (including the scan root itself,
inserted in `Scan()` before recursion begins). Before descending into any
directory — whether reached via a normal path or via a followed symlink
— its `(dev, ino)` key is checked against `visited_dirs_`; if already
present, the directory is skipped rather than re-descended.

This guard is necessary for correctness (no infinite recursion, no
double-counting the same directory's contents twice) but has one
intentional side effect worth documenting explicitly: **directory
traversal order determines which *reference* to a given directory
"wins"** for tree-display purposes. If the same physical directory (same
inode) is reachable two ways — e.g. once via its real path, and again
via a symlink elsewhere in the tree (only relevant when
`--follow-symlinks` is set) — whichever one `readdir()` happens to
return first is the one that gets materialized as a `DirNode` in the
retained tree; the second reference is silently excluded from the
*materialized tree display* (it will not appear as a listed directory in
`largest`/`report` text or JSON output). Its contents are, however,
correctly excluded from double-counting in aggregate totals either way —
that's the entire point of the guard. This is intentional and
documented in `tests/unit/test_scanner.cpp` alongside the test cases
that exercise it; it is not considered a bug, since the guaranteed
invariant is "never double-count," not "show every possible path to
every directory" (the latter is undecidable in general once symlinks are
allowed, since a directory can have unboundedly many paths to it).

### Permission-denied handling

Every directory that could not be `opendir()`'d is recorded in-place: the
`DirNode` is still created (so its parent's `subdir_count` accounts for
it) but flagged `permission_denied = true`, and an entry is appended to
`ScanResult::permission_errors` with the path and `strerror(errno)`.
Individual entries within a directory that fail `fstatat` (e.g. a file
whose specific permissions block stat, or one removed in a race between
`readdir` and `fstatat`) are handled the same way at the entry level and
flag the parent `had_descendant_permission_error = true`.

This flag propagates upward through the recursive unwind, so any
ancestor directory that contains, anywhere in its subtree, a permission
error also knows about it (`had_descendant_permission_error`). The
analyzer uses the aggregate presence of any permission error (root
scan or category-detection probes) to decide the process exit code:
`0` only when nothing was denied, `3` ("partial results") when some
path could not be read — see `include/dsd/cli/exit_codes.h`. Permission
errors are **never** used to silently reduce a reported total without a
trace; the corresponding directory's counted size reflects only what
*was* readable, and the gap is always visible in `permission_errors`.

## Analysis engine

`dsd::analysis::RunAnalysis()` (`src/analysis/analyzer.cpp`) is the
orchestration layer. For a given `AnalysisOptions`, it:

1. Resolves filesystem info for the requested path's mount (device,
   filesystem type, total/used/available bytes, usage percent) via
   `statvfs` and the parsed `/proc/mounts` table (`fsutil::MountTable`),
   and additionally reports "related" filesystems (other real,
   non-pseudo mounts on the host) for context in full reports. Pseudo
   filesystems (`proc`, `sysfs`, `cgroup`, `tmpfs`-for-`/run`, etc.) are
   filtered out of the "related filesystems" list via
   `IsPseudoFilesystem()` so reports aren't cluttered with virtual mounts
   that have no meaningful "disk space."
2. Runs the `Scanner` over the requested path with `ScanOptions`
   translated 1:1 from the CLI flags (`--cross-filesystem`,
   `--follow-symlinks`, `--depth`, `--min-size` when `files`/`report`
   need large-file collection).
3. Flattens the retained `DirNode` tree into a sorted
   `largest_directories` list (`DirectoryUsage` entries), and the
   scanner's `large_files` list into a sorted `largest_files` list
   (`FileUsage` entries), applying the requested top-N caps.
4. If `detect_categories` is set (true for `analyze`/`report`, false for
   `largest`/`files` — these lighter commands intentionally skip the
   extra probing to stay fast and avoid unrelated permission errors),
   runs `DetectCategories()`.
5. If `detect_deleted_open_files` is set (true for `report`), runs
   `ScanDeletedOpenFiles()`.
6. Runs `recommendations::BuildRecommendations()` over everything
   gathered so far.
7. Computes `overall_severity` as the maximum severity across all
   categories, large-file findings, and permission-error presence.

`AnalysisResult` (defined in `include/dsd/types.h`) is the single
structure produced here and consumed unmodified by every output
formatter — there is no formatter-specific re-derivation of data.

### Category detection

`analysis::DetectCategories()` (`src/analysis/category_detector.cpp`)
checks a fixed table of well-known "common space waster" locations
(package manager caches, systemd journal, `/var/log`, `/tmp`/`/var/tmp`,
container/Flatpak/Snap storage, desktop trash, thumbnail caches, browser
caches, the user's `~/.cache`, and installed-but-not-running kernel
packages). For each, it checks existence via `lstat` and, if present,
measures on-disk size using the scanner in a lightweight, non-tree-
retaining, non-cross-filesystem mode (`MeasureDiskUsage()`) so that a
cache directory that happens to contain a bind-mounted subvolume isn't
mis-attributed a huge size that actually belongs to a different
filesystem. See the category table in [README.md](../README.md) for the
full list of category IDs. Every category is reported with a severity
(`Info`/`Warn`) but never removed, cleared, or otherwise acted upon —
category detection is purely informational input to the recommendation
engine.

### Deleted-but-open file detection

`scanner::ScanDeletedOpenFiles()` (`src/scanner/deleted_open_files.cpp`)
walks `/proc/<pid>/fd/*` for every process, and for each file descriptor
whose target is a symlink to a path the kernel has annotated
`(deleted)`, records the owning PID, process name (from
`/proc/<pid>/comm`), the file's last-known path, and its current size
(via `fstat` on the still-open fd — a deleted file's inode persists,
and its size is fully known, as long as at least one process still holds
it open). This is a common, often surprising, source of disk space that
`du`-style tools miss entirely, since the file has no directory entry
left to walk.

Processes whose `/proc/<pid>/fd` cannot be listed (typically due to not
owning the process and lacking permission) are skipped for that PID
only, and the scan is marked `limited = true` so the caller knows the
list may be incomplete; the scan is never treated as a hard failure —
partial visibility into other users' processes is expected when running
unprivileged, and is surfaced rather than hidden.

## Recommendation engine

`recommendations::BuildRecommendations()`
(`src/recommendations/recommendation_engine.cpp`) is a pure function:
`(categories, largest_directories, largest_files, deleted_open_files) ->
vector<Recommendation>`. It performs no filesystem access of its own —
by construction, it cannot delete or modify anything, because it never
touches a file descriptor or path in a mutating way; it only reads
already-collected data structures and produces human-readable text plus
a *suggested* shell command (`command_hint`) that the user would have to
run themselves (e.g. `du -sh ~/.cache/*`, `journalctl --disk-usage`).
Every `Recommendation` carries an explicit `implies_deletion` field,
which is always `false` in this codebase — there is no code path that
sets it `true` — and both the text formatter and this document treat
that as a hard invariant, not just a default (see
`tests/unit/test_formatter_json.cpp`, "recommendations never claim
implies_deletion=true", and `tests/unit/test_recommendation_engine.cpp`).

A small per-category "hint table" (`CategoryHints()`) maps each category
ID to appropriate wording and a command hint; unknown/future category
IDs fall back to a generic template rather than being silently dropped,
so adding a new category to the detector can never produce a
recommendation with no explanatory text.

## Output formatting architecture

`output::FormatResult()` (`src/output/formatter.cpp`) dispatches on
`FormatOptions::format` to one of three independent formatter functions
— `FormatTextResult`, `FormatJsonResult`, `FormatMarkdownResult` — each
in its own translation unit (`text_formatter.cpp`, `json_formatter.cpp`,
`markdown_formatter.cpp`) sharing only small helpers from
`formatters_internal.h` (byte humanization, severity-to-tag/label
mapping). None of the three formatters can affect what was scanned or
analyzed; they only render an already-complete `AnalysisResult`.

Color handling (`output/color.{h,cpp}`) is centralized: ANSI color codes
are only ever emitted by the text formatter, and only when
`FormatOptions::color_enabled` is true. `color_enabled` is computed once
in the CLI layer as `isatty(STDOUT_FILENO) && !--no-color` (see
`src/cli/cli_app.cpp`), so redirecting output to a file or pipe
automatically disables color without needing an explicit flag, per the
project's requirement to auto-disable colors when not attached to a
terminal. `--output FILE` writes the *already-formatted* string to a
file via standard iostream, after formatting — it does not change how
`isatty()` is evaluated (still checked against the process's real
stdout), so writing to `--output FILE` while stdout also happens to be a
terminal still behaves as if colors were being decided for stdout, which
is the conservative, predictable choice.

### Redaction of sensitive filenames

The deleted-open-files list is the one place in the tool's data model
where an arbitrary, user-controlled string (a full file path, which may
embed usernames, project names, or other identifying information) is a
direct output field (`DeletedOpenFile::original_path`). Per the safety
requirement to avoid exposing sensitive filenames unless explicitly
requested, all three formatters treat this field identically:

- **Text and Markdown**: the deleted-open-files table only has a "Path"
  column at all when `FormatOptions::verbose` is true; by default the
  column is omitted entirely (PID, process name, and size are always
  shown, since they're needed to identify and reclaim the space, and
  are not filesystem paths).
- **JSON**: the `original_path` key is always present (JSON output stays
  "fully structured" regardless of flags), but its value is the JSON
  literal `null` unless `--verbose` was passed, in which case it holds
  the real path string.

This is implemented once, at the point where each formatter emits a
`DeletedOpenFile` record, rather than by filtering the `AnalysisResult`
itself — the analyzer's output always contains the real path
internally, and only the presentation layer redacts it, which keeps the
redaction policy in exactly the three places (`text_formatter.cpp`,
`markdown_formatter.cpp`, `json_formatter.cpp`) that are responsible for
turning data into user-visible text. See
`tests/unit/test_formatter_json.cpp`, `test_formatter_markdown.cpp`, and
`test_formatter_text.cpp` for the tests locking this in for all three
formats and both the verbose and non-verbose cases.

## CLI layer

`cli::ParseArgs()` (`src/cli/args.cpp`) turns `argv` into a `ParsedArgs`
struct with no side effects — it does not touch the filesystem — so it
is fully unit-testable (see `tests/unit/test_args.cpp`) without any real
paths or fixtures. Malformed input (unknown subcommand, missing option
value, invalid `--format` value, extra positional arguments, unknown
flags) throws a `cli::UsageError`, which `main.cpp` catches and maps to
exit code `2`.

`cli::CliApp` (`src/cli/cli_app.cpp`) is the thin layer that:

1. Owns the `--help`/`--version` text (kept centralized so they can't
   drift from the actual flag set).
2. Translates `ParsedArgs` into `analysis::AnalysisOptions` and
   `output::FormatOptions` (one clear point where CLI flag semantics
   become internal option semantics — see the mount-boundary and
   symlink discussion above for how `--cross-filesystem` and
   `--follow-symlinks` map directly onto `ScanOptions`).
3. Calls `analysis::RunAnalysis()`, catches `analysis::AnalysisError` for
   unrecoverable setup problems (mapped to exit code `1`), and otherwise
   returns exit code `3` whenever `AnalysisResult::permission_errors` is
   non-empty, or `0` when it is empty (see `kExitPartialResults` in
   `include/dsd/cli/exit_codes.h`).
4. Calls `output::FormatResult()` and writes to stdout or `--output
   FILE`.

`main.cpp` itself is intentionally minimal: it constructs a `CliApp`,
calls `Run(argc, argv)`, and returns its exit code — all actual logic
lives in the layers above so it can be exercised by unit tests without
needing a `main()`.

## Security considerations

- **Read-only by construction, not by convention.** There is no file
  descriptor anywhere in the codebase opened with a write, truncate, or
  create flag, no call to `unlink`/`remove`/`rename`/`rmdir`, no call to
  `chmod`/`chown`/`fchmodat`, and no call that starts, stops, restarts,
  or signals another process or service. This is not merely a stated
  policy — a reviewer can verify it directly: `grep -rn` for `system(`,
  `popen(`, `exec` (any variant), `unlink`, `remove(`, `rename(`,
  `rmdir(`, `chmod`, `chown`, `kill(` across `src/` and `include/` finds
  nothing that mutates the filesystem or process table (the analyzer
  measures package-manager cache and kernel-package directories by
  reading directory metadata only, never by invoking `apt`/`dnf`/`snap`/
  `flatpak`/`journalctl`/etc.).
- **No external command execution at all.** The tool never spawns a
  subprocess (no `system()`, `popen()`, or `fork`+`exec`). All filesystem
  and process introspection uses native Linux syscalls and `/proc`
  directly (`opendir`/`readdir`/`fstatat`/`lstat`/`statvfs` for the
  filesystem; reading `/proc/<pid>/fd`, `/proc/<pid>/comm`, and
  `/proc/mounts` for process and mount introspection). This both avoids
  the performance and security risk of shelling out (argument injection,
  `$PATH` dependence, locale/formatting differences across `du`/`df`
  versions) and satisfies the project's zero-unnecessary-dependency,
  "prefer native Linux APIs" requirement.
- **No privilege escalation is attempted or required.** The tool never
  calls `setuid`/`setgid`/`seteuid` and does not require or check for
  root; it degrades gracefully (via `permission_denied` /
  `deleted_open_scan_limited`) when run unprivileged and simply reports
  less than it could with elevated privileges, rather than failing or
  attempting to gain them.
- **Sensitive filename redaction** is described above; the goal is that
  the default output of `report --format json` can be safely pasted
  into a bug report or shared with a third party without incidentally
  leaking a filename that reveals a username, project name, or other
  identifying detail from a deleted-but-still-open file, unless the user
  explicitly opts in with `--verbose`.
- **Symlinks are never followed by default**, which also means the tool
  cannot be tricked by a maliciously crafted symlink (e.g. one planted by
  another user in a world-writable temp directory) into traversing
  outside the requested path or into a location the invoking user
  wouldn't otherwise have reason to read, unless `--follow-symlinks` is
  explicitly requested.
- **No telemetry, no network access.** The tool makes no network
  connections of any kind; nothing is transmitted anywhere. All output
  is local (stdout or `--output FILE`).

## Known-fixed issues (for historical context)

During development, `text_formatter.cpp`'s "Largest Directories" section
originally annotated *every* directory with `is_separate_filesystem =
true` with the text "use `--cross-filesystem` to include its contents,"
regardless of whether that flag had actually been passed. Given the
mount-boundary invariant above (a `DirNode` can only be
`is_mount_boundary = true` when `--cross-filesystem` *was* in effect),
this was always a stale/incorrect instruction — the directory's contents
were, in fact, already included, because that's the only way the flag
could be set at all. The annotation was corrected to state that the
contents were included *because* `--cross-filesystem` was specified, a
now-dead `boundary_skipped` field on `DirNode` (which nothing ever
populated) was removed, and regression tests were added in
`tests/unit/test_scanner.cpp` asserting both that a skipped boundary
never produces a child `DirNode` and that a crossed boundary does. This
is called out here because it's a good example of the kind of subtle
mismatch between "what a flag technically means in the data model" and
"what a human reader would infer from prose next to it" that this
document is meant to help future contributors avoid repeating.
