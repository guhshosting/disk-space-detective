// SPDX-License-Identifier: MIT
#include <iomanip>
#include <sstream>

#include "dsd/filesystem/byte_format.h"
#include "dsd/version.h"
#include "formatters_internal.h"

namespace dsd::output {

namespace {

std::string Pct(double v) {
  std::ostringstream os;
  os << std::fixed << std::setprecision(1) << v << "%";
  return os.str();
}

void WriteFilesystemSection(std::ostringstream& os, const dsd::AnalysisResult& r) {
  os << "## Filesystem\n\n";
  os << "| Field | Value |\n|---|---|\n";
  os << "| Mount point | " << r.filesystem.mount_point << " |\n";
  os << "| Filesystem type | " << r.filesystem.fs_type << " |\n";
  os << "| Source | " << r.filesystem.source << " |\n";
  os << "| Total | " << dsd::fsutil::HumanizeBytes(r.filesystem.total_bytes) << " |\n";
  os << "| Used | " << dsd::fsutil::HumanizeBytes(r.filesystem.used_bytes) << " |\n";
  os << "| Available | " << dsd::fsutil::HumanizeBytes(r.filesystem.available_bytes) << " |\n";
  os << "| Usage | " << Pct(r.filesystem.usage_percent) << " |\n\n";

  if (!r.related_filesystems.empty()) {
    os << "### Nested mount points\n\n";
    os << "| Mount point | Type | Used | Total |\n|---|---|---|---|\n";
    for (const auto& fs : r.related_filesystems) {
      os << "| " << fs.mount_point << " | " << fs.fs_type << " | " << dsd::fsutil::HumanizeBytes(fs.used_bytes)
         << " | " << dsd::fsutil::HumanizeBytes(fs.total_bytes) << " |\n";
    }
    os << "\n";
  }
}

void WriteLargestDirectories(std::ostringstream& os, const dsd::AnalysisResult& r) {
  os << "## Largest Directories\n\n";
  if (r.largest_directories.empty()) {
    os << "_None found._\n\n";
    return;
  }
  os << "| Path | Disk usage | Files | Notes |\n|---|---|---|---|\n";
  for (const auto& d : r.largest_directories) {
    std::string notes;
    if (d.is_separate_filesystem) notes += "separate filesystem; ";
    if (d.truncated_by_permissions) notes += "permission-limited; ";
    os << "| " << d.path << " | " << dsd::fsutil::HumanizeBytes(d.disk_bytes) << " | " << d.file_count << " | "
       << notes << " |\n";
  }
  os << "\n";
}

void WriteLargestFiles(std::ostringstream& os, const dsd::AnalysisResult& r) {
  os << "## Largest Files\n\n";
  if (r.largest_files.empty()) {
    os << "_None found at or above the configured size threshold._\n\n";
    return;
  }
  os << "| Path | Disk usage | Apparent size | Sparse |\n|---|---|---|---|\n";
  for (const auto& f : r.largest_files) {
    os << "| " << f.path << " | " << dsd::fsutil::HumanizeBytes(f.disk_bytes) << " | "
       << dsd::fsutil::HumanizeBytes(f.apparent_bytes) << " | " << (f.is_sparse ? "yes" : "no") << " |\n";
  }
  os << "\n";
}

void WriteCategories(std::ostringstream& os, const dsd::AnalysisResult& r) {
  os << "## Potential Space Consumers\n\n";
  bool any = false;
  for (const auto& c : r.categories) {
    if (!c.exists) continue;
    any = true;
    os << "- **[" << dsd::SeverityToString(c.severity) << "]** " << c.label;
    if (c.measured && c.disk_bytes > 0) os << " — " << dsd::fsutil::HumanizeBytes(c.disk_bytes);
    os << " (`" << c.path << "`)\n";
  }
  if (!r.largest_files.empty()) {
    any = true;
    const auto& top = r.largest_files.front();
    os << "- **[" << (r.largest_files.size() > 1 ? "WARN" : "INFO") << "]** " << r.largest_files.size()
       << " unusually large file(s) found; largest: `" << top.path << "` (" << dsd::fsutil::HumanizeBytes(top.disk_bytes)
       << ")\n";
  }
  if (!any) os << "_No notable space consumers detected._\n";
  os << "\n";
}

void WriteDeletedOpen(std::ostringstream& os, const dsd::AnalysisResult& r, bool verbose) {
  if (!r.deleted_open_scan_attempted) return;
  os << "## Deleted-but-Open Files\n\n";
  if (r.deleted_open_files.empty()) {
    os << "_None detected._\n\n";
    return;
  }
  // The original filename can contain sensitive information, so it is only
  // included when explicitly requested via --verbose.
  if (verbose) {
    os << "| PID | Process | Size | Original Path |\n|---|---|---|---|\n";
    for (const auto& f : r.deleted_open_files) {
      os << "| " << f.pid << " | " << f.process_name << " | " << dsd::fsutil::HumanizeBytes(f.size_bytes)
         << " | " << f.original_path << " |\n";
    }
  } else {
    os << "| PID | Process | Size |\n|---|---|---|\n";
    for (const auto& f : r.deleted_open_files) {
      os << "| " << f.pid << " | " << f.process_name << " | " << dsd::fsutil::HumanizeBytes(f.size_bytes) << " |\n";
    }
  }
  os << "\n_Disk space is not reclaimed until the owning process closes these files._\n\n";
}

void WritePermissionErrors(std::ostringstream& os, const dsd::AnalysisResult& r) {
  if (r.permission_errors.empty()) return;
  os << "## Permission Errors\n\n";
  os << "| Path | Reason |\n|---|---|\n";
  size_t shown = 0;
  for (const auto& e : r.permission_errors) {
    os << "| " << e.path << " | " << e.reason << " |\n";
    if (++shown >= 20) {
      os << "| ... | " << (r.permission_errors.size() - shown) << " more |\n";
      break;
    }
  }
  os << "\n";
}

void WriteRecommendations(std::ostringstream& os, const dsd::AnalysisResult& r) {
  os << "## Recommendations\n\n";
  if (r.recommendations.empty()) {
    os << "_No recommendations at this time._\n\n";
    return;
  }
  for (const auto& rec : r.recommendations) {
    os << "- **[" << dsd::SeverityToString(rec.severity) << "] " << rec.title << "** — " << rec.detail;
    if (!rec.command_hint.empty()) os << " `" << rec.command_hint << "`";
    os << "\n";
  }
  os << "\n_No files were modified. This tool is read-only._\n\n";
}

}  // namespace

std::string FormatMarkdownResult(const dsd::AnalysisResult& r, const FormatOptions& options) {
  std::ostringstream os;
  os << "# Disk Space Detective " << dsd::kVersionString << "\n\n";
  os << "Analyzed `" << r.requested_path << "` at " << r.generated_at_iso8601 << " on " << r.hostname << ".\n\n";

  switch (options.mode) {
    case ReportMode::Analyze:
      WriteFilesystemSection(os, r);
      WriteLargestDirectories(os, r);
      WriteCategories(os, r);
      WritePermissionErrors(os, r);
      os << "**Overall:** " << dsd::SeverityToString(r.overall_severity) << "\n";
      break;
    case ReportMode::Largest:
      WriteFilesystemSection(os, r);
      WriteLargestDirectories(os, r);
      WritePermissionErrors(os, r);
      break;
    case ReportMode::Files:
      WriteLargestFiles(os, r);
      WritePermissionErrors(os, r);
      break;
    case ReportMode::Report:
      WriteFilesystemSection(os, r);
      WriteLargestDirectories(os, r);
      WriteLargestFiles(os, r);
      WriteCategories(os, r);
      WriteDeletedOpen(os, r, options.verbose);
      WritePermissionErrors(os, r);
      WriteRecommendations(os, r);
      os << "**Overall:** " << dsd::SeverityToString(r.overall_severity) << "\n";
      break;
  }

  return os.str();
}

}  // namespace dsd::output
