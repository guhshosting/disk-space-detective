// SPDX-License-Identifier: MIT
#include <algorithm>
#include <iomanip>
#include <numeric>
#include <sstream>

#include "dsd/filesystem/byte_format.h"
#include "dsd/output/color.h"
#include "dsd/output/formatter.h"
#include "dsd/version.h"
#include "formatters_internal.h"

namespace dsd::output {

namespace {

void Header(std::ostream& os, const std::string& title, bool color) {
  os << Colorize(title, Color::Bold, color) << "\n";
  os << std::string(title.size(), '-') << "\n";
}

std::string SeverityTag(dsd::Severity s, bool color) {
  std::string text = "[" + dsd::SeverityToString(s) + "]";
  return Colorize(text, ColorForSeverity(s), color);
}

void PrintFilesystemSection(std::ostream& os, const dsd::AnalysisResult& r, bool color) {
  Header(os, "Filesystem", color);
  os << std::left << std::setw(20) << "Mount point:" << r.filesystem.mount_point << "\n";
  os << std::left << std::setw(20) << "Filesystem:" << r.filesystem.fs_type << "\n";
  os << std::left << std::setw(20) << "Source:" << r.filesystem.source << "\n";
  os << std::left << std::setw(20) << "Total:" << dsd::fsutil::HumanizeBytes(r.filesystem.total_bytes) << "\n";
  os << std::left << std::setw(20) << "Used:" << dsd::fsutil::HumanizeBytes(r.filesystem.used_bytes) << "\n";
  os << std::left << std::setw(20) << "Available:" << dsd::fsutil::HumanizeBytes(r.filesystem.available_bytes) << "\n";
  std::ostringstream pct;
  pct << std::fixed << std::setprecision(1) << r.filesystem.usage_percent << "%";
  os << std::left << std::setw(20) << "Usage:" << pct.str() << "\n";

  if (!r.related_filesystems.empty()) {
    os << "\n";
    os << "Nested mount points (separate filesystems, not included in the totals above):\n";
    for (const auto& fs : r.related_filesystems) {
      os << "  " << std::left << std::setw(18) << fs.mount_point << " (" << fs.fs_type << ") "
         << dsd::fsutil::HumanizeBytes(fs.used_bytes) << " used of "
         << dsd::fsutil::HumanizeBytes(fs.total_bytes) << "\n";
    }
  }
  os << "\n";
}

void PrintLargestDirectories(std::ostream& os, const dsd::AnalysisResult& r, bool color) {
  Header(os, "Largest Directories", color);
  if (r.largest_directories.empty()) {
    os << "(none found, or directory tree was empty)\n";
  }
  for (const auto& d : r.largest_directories) {
    std::string marker = d.is_separate_filesystem ? " *" : (d.truncated_by_permissions ? " !" : "");
    os << "  " << std::left << std::setw(40) << d.path << std::right << std::setw(12)
       << dsd::fsutil::HumanizeBytes(d.disk_bytes) << marker << "\n";
  }
  if (std::any_of(r.largest_directories.begin(), r.largest_directories.end(),
                   [](const dsd::DirectoryUsage& d) { return d.is_separate_filesystem; })) {
    // Any directory reaching this list with is_separate_filesystem=true was
    // necessarily traversed under --cross-filesystem: mount points skipped
    // by the default boundary-respecting behavior never enter the retained
    // tree at all (they only appear in the Filesystem Boundaries section
    // below), so this note must never claim the contents were excluded here.
    os << "  (* separate filesystem; its contents were included because --cross-filesystem was specified)\n";
  }
  if (std::any_of(r.largest_directories.begin(), r.largest_directories.end(),
                   [](const dsd::DirectoryUsage& d) { return d.truncated_by_permissions; })) {
    os << "  (! some contents could not be read due to permissions; size may be understated)\n";
  }
  os << "\n";
}

void PrintLargestFiles(std::ostream& os, const dsd::AnalysisResult& r, bool color) {
  Header(os, "Largest Files", color);
  if (r.largest_files.empty()) {
    os << "(no files found at or above the size threshold)\n";
  }
  for (const auto& f : r.largest_files) {
    os << "  " << std::left << std::setw(52) << f.path << std::right << std::setw(10)
       << dsd::fsutil::HumanizeBytes(f.disk_bytes);
    if (f.is_sparse) os << "  (sparse; apparent size " << dsd::fsutil::HumanizeBytes(f.apparent_bytes) << ")";
    os << "\n";
  }
  os << "\n";
}

void PrintMountBoundaries(std::ostream& os, const dsd::AnalysisResult& r, bool color) {
  if (r.mount_boundaries.empty()) return;
  Header(os, "Filesystem Boundaries", color);
  for (const auto& b : r.mount_boundaries) {
    os << "  " << b.path << " is a separate filesystem"
       << (b.skipped ? " - not traversed (use --cross-filesystem to include)" : " - traversed (--cross-filesystem)")
       << "\n";
  }
  os << "\n";
}

void PrintPermissionErrors(std::ostream& os, const dsd::AnalysisResult& r, bool color) {
  if (r.permission_errors.empty()) return;
  Header(os, "Permission Errors", color);
  os << "The following paths could not be fully read; reported sizes may be understated.\n";
  size_t shown = 0;
  for (const auto& e : r.permission_errors) {
    os << "  " << SeverityTag(dsd::Severity::Info, color) << " " << e.path << ": " << e.reason << "\n";
    if (++shown >= 20) {
      os << "  ... and " << (r.permission_errors.size() - shown) << " more\n";
      break;
    }
  }
  os << "\n";
}

void PrintCategories(std::ostream& os, const dsd::AnalysisResult& r, bool color) {
  Header(os, "Potential Space Consumers", color);
  bool any = false;
  for (const auto& c : r.categories) {
    if (!c.exists) continue;
    any = true;
    os << SeverityTag(c.severity, color) << " " << c.label;
    if (c.measured && c.disk_bytes > 0) {
      os << " contains " << dsd::fsutil::HumanizeBytes(c.disk_bytes);
    } else if (!c.measured) {
      os << " detected (inferred, not size-measured)";
    }
    os << "  (" << c.path << ")\n";
  }
  if (!r.deleted_open_files.empty()) {
    any = true;
    const uint64_t total = std::accumulate(
        r.deleted_open_files.begin(), r.deleted_open_files.end(), uint64_t{0},
        [](uint64_t sum, const auto& f) { return sum + f.size_bytes; });
    os << SeverityTag(dsd::Severity::Info, color) << " " << dsd::fsutil::HumanizeBytes(total)
       << " held by deleted-but-open files (see below)\n";
  }
  if (!r.largest_files.empty()) {
    any = true;
    const auto& top = r.largest_files.front();
    dsd::Severity sev = r.largest_files.size() > 1 ? dsd::Severity::Warn : dsd::Severity::Info;
    os << SeverityTag(sev, color) << " " << r.largest_files.size() << " unusually large file(s) found; largest: "
       << top.path << " (" << dsd::fsutil::HumanizeBytes(top.disk_bytes) << ")\n";
  }
  if (!any) {
    os << "No notable space consumers detected.\n";
  }
  os << "\n";
}

void PrintDeletedOpenFiles(std::ostream& os, const dsd::AnalysisResult& r, bool color, bool verbose) {
  if (!r.deleted_open_scan_attempted) return;
  Header(os, "Deleted-but-Open Files", color);
  if (r.deleted_open_files.empty()) {
    os << "None detected.\n";
  } else {
    os << std::left << std::setw(8) << "PID" << std::setw(24) << "Process" << std::setw(12) << "Size";
    // The original filename can contain sensitive information, so it is
    // only shown when explicitly requested via --verbose.
    if (verbose) os << "  Original Path";
    os << "\n";
    for (const auto& f : r.deleted_open_files) {
      os << std::left << std::setw(8) << f.pid << std::setw(24) << f.process_name << std::setw(12)
         << dsd::fsutil::HumanizeBytes(f.size_bytes);
      if (verbose) os << "  " << f.original_path;
      os << "\n";
    }
    os << "\nDisk space held by these files is not reclaimed until the owning process closes them "
          "(e.g. by restarting the process or service).\n";
  }
  if (r.deleted_open_scan_limited) {
    os << "(Note: some processes' open files could not be inspected due to permission restrictions; "
          "re-run as root for a complete picture.)\n";
  }
  os << "\n";
}

void PrintRecommendations(std::ostream& os, const dsd::AnalysisResult& r, bool color) {
  Header(os, "Recommendations", color);
  if (r.recommendations.empty()) {
    os << "No recommendations at this time.\n";
  }
  for (const auto& rec : r.recommendations) {
    os << SeverityTag(rec.severity, color) << " " << rec.title << "\n";
    os << "    " << rec.detail << "\n";
    if (!rec.command_hint.empty()) {
      os << "    -> " << rec.command_hint << "\n";
    }
  }
  os << "\nNo files were modified. This tool is read-only.\n\n";
}

}  // namespace

std::string FormatTextResult(const dsd::AnalysisResult& r, const FormatOptions& options) {
  std::ostringstream os;
  const bool color = options.color_enabled;

  if (!options.quiet) {
    os << Colorize(std::string("Disk Space Detective ") + dsd::kVersionString, Color::Bold, color) << "\n";
    os << "Analyzed: " << r.requested_path << "  (" << r.generated_at_iso8601 << ")\n\n";
  }

  switch (options.mode) {
    case ReportMode::Analyze: {
      PrintFilesystemSection(os, r, color);
      PrintLargestDirectories(os, r, color);
      PrintCategories(os, r, color);
      if (!r.permission_errors.empty()) PrintPermissionErrors(os, r, color);
      os << "Overall: " << Colorize(dsd::SeverityToString(r.overall_severity), ColorForSeverity(r.overall_severity), color) << "\n";
      break;
    }
    case ReportMode::Largest: {
      PrintFilesystemSection(os, r, color);
      PrintLargestDirectories(os, r, color);
      PrintMountBoundaries(os, r, color);
      PrintPermissionErrors(os, r, color);
      break;
    }
    case ReportMode::Files: {
      PrintLargestFiles(os, r, color);
      PrintPermissionErrors(os, r, color);
      break;
    }
    case ReportMode::Report: {
      PrintFilesystemSection(os, r, color);
      PrintLargestDirectories(os, r, color);
      PrintLargestFiles(os, r, color);
      PrintMountBoundaries(os, r, color);
      PrintCategories(os, r, color);
      PrintDeletedOpenFiles(os, r, color, options.verbose);
      PrintPermissionErrors(os, r, color);
      PrintRecommendations(os, r, color);
      os << "Overall: " << Colorize(dsd::SeverityToString(r.overall_severity), ColorForSeverity(r.overall_severity), color) << "\n";
      break;
    }
  }

  return os.str();
}

}  // namespace dsd::output
