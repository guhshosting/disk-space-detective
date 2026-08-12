// SPDX-License-Identifier: MIT
#include "dsd/analysis/analyzer.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <numeric>

#include "dsd/analysis/category_detector.h"
#include "dsd/filesystem/filesystem_info.h"
#include "dsd/filesystem/mount_table.h"
#include "dsd/filesystem/path_utils.h"
#include "dsd/recommendations/recommendation_engine.h"
#include "dsd/scanner/deleted_open_files.h"
#include "dsd/scanner/scanner.h"
#include "dsd/version.h"

namespace dsd::analysis {

namespace {

std::string NowIso8601() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t t = std::chrono::system_clock::to_time_t(now);
  std::tm tm_buf{};
  ::gmtime_r(&t, &tm_buf);
  char buf[32];
  std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_buf);
  return std::string(buf);
}

std::string Hostname() {
  char buf[256];
  if (::gethostname(buf, sizeof(buf)) == 0) {
    buf[sizeof(buf) - 1] = '\0';
    return std::string(buf);
  }
  return "unknown";
}

std::string HomeDirectory() {
  const char* home = std::getenv("HOME");
  return home != nullptr ? std::string(home) : std::string();
}

void FlattenDirectoryTree(const dsd::scanner::DirNode* node, std::vector<dsd::DirectoryUsage>* out) {
  if (node == nullptr) return;
  for (const auto& child : node->children) {
    dsd::DirectoryUsage du;
    du.path = child->path;
    du.apparent_bytes = child->apparent_bytes;
    du.disk_bytes = child->disk_bytes;
    du.file_count = child->file_count;
    du.subdir_count = child->subdir_count;
    du.is_separate_filesystem = child->is_mount_boundary;
    du.truncated_by_permissions = child->permission_denied || child->had_descendant_permission_error;
    out->push_back(std::move(du));
    FlattenDirectoryTree(child.get(), out);
  }
}

dsd::Severity MaxSeverity(dsd::Severity a, dsd::Severity b) {
  return static_cast<int>(a) >= static_cast<int>(b) ? a : b;
}

// Pseudo/virtual filesystems that do not represent real backing storage and
// are not useful in a "which real disks/partitions am I using" report.
bool IsPseudoFilesystem(const std::string& fs_type) {
  static const std::vector<std::string> kPseudo = {
      "proc",     "sysfs",      "cgroup",    "cgroup2",   "devtmpfs",  "devpts",
      "securityfs", "pstore",   "bpf",       "binfmt_misc", "autofs",  "mqueue",
      "tracefs",  "debugfs",    "configfs",  "fusectl",   "hugetlbfs", "ramfs",
      "rpc_pipefs", "nsfs",     "efivarfs",  "fuse.gvfsd-fuse",
  };
  return std::find(kPseudo.begin(), kPseudo.end(), fs_type) != kPseudo.end();
}

}  // namespace

dsd::AnalysisResult RunAnalysis(const AnalysisOptions& options) {
  std::string canonical_path;
  try {
    canonical_path = dsd::fsutil::CanonicalizePath(options.requested_path);
  } catch (const std::exception& e) {
    throw AnalysisError(std::string("cannot resolve path: ") + e.what());
  }

  struct stat root_stat{};
  if (::stat(canonical_path.c_str(), &root_stat) != 0 || !S_ISDIR(root_stat.st_mode)) {
    throw AnalysisError(canonical_path + " is not a directory or is not accessible");
  }

  dsd::AnalysisResult result;
  result.analyzer_version = dsd::kVersionString;
  result.generated_at_iso8601 = NowIso8601();
  result.hostname = Hostname();
  result.requested_path = canonical_path;
  result.crossed_filesystems = options.cross_filesystems;
  result.followed_symlinks = options.follow_symlinks;

  const dsd::fsutil::MountTable mounts = dsd::fsutil::MountTable::LoadFromProc();
  result.filesystem = dsd::fsutil::QueryFilesystemInfo(canonical_path, mounts);

  // Related filesystems: mounts nested underneath the requested path (e.g.
  // /home, /boot, /boot/efi when analyzing /). These are reported
  // separately rather than silently folded into the parent's totals.
  std::vector<std::string> seen_mount_points;
  for (const auto& entry : mounts.entries()) {
    if (entry.target == result.filesystem.mount_point) continue;
    if (!dsd::fsutil::IsSameOrSubPath(canonical_path, entry.target)) continue;
    if (entry.target == canonical_path) continue;
    if (IsPseudoFilesystem(entry.fs_type)) continue;
    if (std::find(seen_mount_points.begin(), seen_mount_points.end(), entry.target) != seen_mount_points.end()) {
      continue;  // /proc/mounts can list the same mount point twice in some namespaces
    }

    dsd::FilesystemInfo nested;
    try {
      nested = dsd::fsutil::QueryFilesystemInfo(entry.target, mounts);
    } catch (const std::exception&) {
      continue;
    }
    if (nested.device_id == result.filesystem.device_id) continue;  // same fs, bind mount alias
    if (nested.total_bytes == 0) continue;  // no real capacity to report
    seen_mount_points.push_back(entry.target);
    result.related_filesystems.push_back(nested);
  }

  dsd::scanner::ScanOptions scan_options;
  scan_options.cross_filesystems = options.cross_filesystems;
  scan_options.follow_symlinks = options.follow_symlinks;
  scan_options.collect_directory_tree = true;
  scan_options.collect_large_files = options.collect_large_files;
  scan_options.min_file_size_bytes = options.min_file_size_bytes;
  scan_options.retain_depth = std::max(0, options.directory_depth);

  dsd::scanner::Scanner scanner(scan_options);
  dsd::scanner::ScanResult scan_result;
  try {
    scan_result = scanner.Scan(canonical_path);
  } catch (const std::exception& e) {
    throw AnalysisError(std::string("scan failed: ") + e.what());
  }

  std::vector<dsd::DirectoryUsage> flat_dirs;
  FlattenDirectoryTree(scan_result.root.get(), &flat_dirs);
  std::sort(flat_dirs.begin(), flat_dirs.end(),
            [](const dsd::DirectoryUsage& a, const dsd::DirectoryUsage& b) { return a.disk_bytes > b.disk_bytes; });
  if (flat_dirs.size() > static_cast<size_t>(std::max(0, options.top_n_directories))) {
    flat_dirs.resize(static_cast<size_t>(options.top_n_directories));
  }
  result.largest_directories = std::move(flat_dirs);

  std::vector<dsd::FileUsage> files = std::move(scan_result.large_files);
  std::sort(files.begin(), files.end(),
            [](const dsd::FileUsage& a, const dsd::FileUsage& b) { return a.disk_bytes > b.disk_bytes; });
  if (files.size() > static_cast<size_t>(std::max(0, options.top_n_files))) {
    files.resize(static_cast<size_t>(options.top_n_files));
  }
  result.largest_files = std::move(files);

  result.mount_boundaries = std::move(scan_result.mount_boundaries);
  result.permission_errors = std::move(scan_result.permission_errors);

  if (options.detect_categories) {
    result.categories =
        DetectCategories(HomeDirectory(), result.filesystem.total_bytes, &result.permission_errors);
  }

  if (options.detect_deleted_open_files) {
    dsd::scanner::DeletedOpenScanOutcome outcome = dsd::scanner::ScanDeletedOpenFiles();
    result.deleted_open_files = std::move(outcome.files);
    result.deleted_open_scan_attempted = outcome.attempted;
    result.deleted_open_scan_limited = outcome.limited;
    std::sort(result.deleted_open_files.begin(), result.deleted_open_files.end(),
              [](const dsd::DeletedOpenFile& a, const dsd::DeletedOpenFile& b) {
                return a.size_bytes > b.size_bytes;
              });
  }

  // Overall severity: worst of filesystem fullness and category findings.
  dsd::Severity overall = dsd::Severity::Info;
  if (result.filesystem.usage_percent >= 90.0) {
    overall = dsd::Severity::Critical;
  } else if (result.filesystem.usage_percent >= 75.0) {
    overall = MaxSeverity(overall, dsd::Severity::Warn);
  }
  overall = std::accumulate(result.categories.begin(), result.categories.end(), overall,
                            [](dsd::Severity acc, const auto& c) { return MaxSeverity(acc, c.severity); });
  if (result.largest_files.size() > 1) {
    overall = MaxSeverity(overall, dsd::Severity::Warn);
  } else if (result.largest_files.size() == 1) {
    overall = MaxSeverity(overall, dsd::Severity::Info);
  }
  result.overall_severity = overall;

  result.recommendations = dsd::recommendations::BuildRecommendations(result);

  return result;
}

}  // namespace dsd::analysis
