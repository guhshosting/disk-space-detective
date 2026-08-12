// SPDX-License-Identifier: MIT
#include <cstdio>
#include <sstream>

#include "dsd/version.h"
#include "formatters_internal.h"

namespace dsd::output {

namespace {

std::string EscapeJson(const std::string& in) {
  std::string out;
  out.reserve(in.size() + 8);
  for (unsigned char c : in) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out += static_cast<char>(c);
        }
    }
  }
  return out;
}

std::string Str(const std::string& v) { return "\"" + EscapeJson(v) + "\""; }
std::string Num(uint64_t v) { return std::to_string(v); }
std::string Num(double v) {
  std::ostringstream os;
  os.precision(2);
  os << std::fixed << v;
  return os.str();
}
std::string Bool(bool v) { return v ? "true" : "false"; }

void WriteFilesystemInfo(std::ostringstream& os, const dsd::FilesystemInfo& fs) {
  os << "{"
     << "\"mount_point\":" << Str(fs.mount_point) << ","
     << "\"filesystem_type\":" << Str(fs.fs_type) << ","
     << "\"source\":" << Str(fs.source) << ","
     << "\"total_bytes\":" << Num(fs.total_bytes) << ","
     << "\"used_bytes\":" << Num(fs.used_bytes) << ","
     << "\"available_bytes\":" << Num(fs.available_bytes) << ","
     << "\"usage_percent\":" << Num(fs.usage_percent)
     << "}";
}

}  // namespace

std::string FormatJsonResult(const dsd::AnalysisResult& r, const FormatOptions& options) {
  std::ostringstream os;
  os << "{\n";
  os << "  \"analyzer\": {\"name\": " << Str(dsd::kProgramName) << ", \"version\": " << Str(r.analyzer_version) << "},\n";
  os << "  \"generated_at\": " << Str(r.generated_at_iso8601) << ",\n";
  os << "  \"hostname\": " << Str(r.hostname) << ",\n";
  os << "  \"requested_path\": " << Str(r.requested_path) << ",\n";
  os << "  \"crossed_filesystems\": " << Bool(r.crossed_filesystems) << ",\n";
  os << "  \"followed_symlinks\": " << Bool(r.followed_symlinks) << ",\n";

  os << "  \"filesystem\": ";
  WriteFilesystemInfo(os, r.filesystem);
  os << ",\n";

  os << "  \"related_filesystems\": [";
  for (size_t i = 0; i < r.related_filesystems.size(); ++i) {
    if (i) os << ",";
    os << "\n    ";
    WriteFilesystemInfo(os, r.related_filesystems[i]);
  }
  os << (r.related_filesystems.empty() ? "" : "\n  ") << "],\n";

  os << "  \"largest_directories\": [";
  for (size_t i = 0; i < r.largest_directories.size(); ++i) {
    const auto& d = r.largest_directories[i];
    if (i) os << ",";
    os << "\n    {"
       << "\"path\":" << Str(d.path) << ","
       << "\"apparent_bytes\":" << Num(d.apparent_bytes) << ","
       << "\"disk_bytes\":" << Num(d.disk_bytes) << ","
       << "\"file_count\":" << Num(d.file_count) << ","
       << "\"subdir_count\":" << Num(d.subdir_count) << ","
       << "\"is_separate_filesystem\":" << Bool(d.is_separate_filesystem) << ","
       << "\"truncated_by_permissions\":" << Bool(d.truncated_by_permissions)
       << "}";
  }
  os << (r.largest_directories.empty() ? "" : "\n  ") << "],\n";

  os << "  \"largest_files\": [";
  for (size_t i = 0; i < r.largest_files.size(); ++i) {
    const auto& f = r.largest_files[i];
    if (i) os << ",";
    os << "\n    {"
       << "\"path\":" << Str(f.path) << ","
       << "\"apparent_bytes\":" << Num(f.apparent_bytes) << ","
       << "\"disk_bytes\":" << Num(f.disk_bytes) << ","
       << "\"is_sparse\":" << Bool(f.is_sparse) << ","
       << "\"is_symlink\":" << Bool(f.is_symlink)
       << "}";
  }
  os << (r.largest_files.empty() ? "" : "\n  ") << "],\n";

  os << "  \"mount_boundaries\": [";
  for (size_t i = 0; i < r.mount_boundaries.size(); ++i) {
    const auto& b = r.mount_boundaries[i];
    if (i) os << ",";
    os << "\n    {\"path\":" << Str(b.path) << ",\"filesystem_type\":" << Str(b.fs_type)
       << ",\"skipped\":" << Bool(b.skipped) << "}";
  }
  os << (r.mount_boundaries.empty() ? "" : "\n  ") << "],\n";

  os << "  \"permission_errors\": [";
  for (size_t i = 0; i < r.permission_errors.size(); ++i) {
    const auto& e = r.permission_errors[i];
    if (i) os << ",";
    os << "\n    {\"path\":" << Str(e.path) << ",\"reason\":" << Str(e.reason) << "}";
  }
  os << (r.permission_errors.empty() ? "" : "\n  ") << "],\n";

  os << "  \"categories\": [";
  for (size_t i = 0; i < r.categories.size(); ++i) {
    const auto& c = r.categories[i];
    if (i) os << ",";
    os << "\n    {"
       << "\"id\":" << Str(c.id) << ","
       << "\"label\":" << Str(c.label) << ","
       << "\"path\":" << Str(c.path) << ","
       << "\"disk_bytes\":" << Num(c.disk_bytes) << ","
       << "\"exists\":" << Bool(c.exists) << ","
       << "\"measured\":" << Bool(c.measured) << ","
       << "\"severity\":" << Str(dsd::SeverityToString(c.severity))
       << "}";
  }
  os << (r.categories.empty() ? "" : "\n  ") << "],\n";

  os << "  \"deleted_open_files\": {\n";
  os << "    \"attempted\": " << Bool(r.deleted_open_scan_attempted) << ",\n";
  os << "    \"limited\": " << Bool(r.deleted_open_scan_limited) << ",\n";
  os << "    \"files\": [";
  for (size_t i = 0; i < r.deleted_open_files.size(); ++i) {
    const auto& f = r.deleted_open_files[i];
    if (i) os << ",";
    os << "\n      {"
       << "\"pid\":" << f.pid << ","
       << "\"process_name\":" << Str(f.process_name) << ","
       // The deleted file's original path can contain sensitive information
       // (usernames, project names, etc.) baked into a filename. Per the
       // safety requirement to avoid exposing sensitive filenames unless
       // explicitly requested, this is only populated under --verbose;
       // otherwise the key is still present (fully structured JSON) but
       // its value is null.
       << "\"original_path\":" << (options.verbose ? Str(f.original_path) : "null") << ","
       << "\"size_bytes\":" << Num(f.size_bytes)
       << "}";
  }
  os << (r.deleted_open_files.empty() ? "" : "\n    ") << "]\n";
  os << "  },\n";

  os << "  \"recommendations\": [";
  for (size_t i = 0; i < r.recommendations.size(); ++i) {
    const auto& rec = r.recommendations[i];
    if (i) os << ",";
    os << "\n    {"
       << "\"title\":" << Str(rec.title) << ","
       << "\"detail\":" << Str(rec.detail) << ","
       << "\"command_hint\":" << Str(rec.command_hint) << ","
       << "\"severity\":" << Str(dsd::SeverityToString(rec.severity)) << ","
       << "\"implies_deletion\":" << Bool(rec.implies_deletion)
       << "}";
  }
  os << (r.recommendations.empty() ? "" : "\n  ") << "],\n";

  os << "  \"overall_severity\": " << Str(dsd::SeverityToString(r.overall_severity)) << "\n";
  os << "}\n";
  return os.str();
}

}  // namespace dsd::output
