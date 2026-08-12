// SPDX-License-Identifier: MIT
#include "dsd/analysis/category_detector.h"

#include <sys/stat.h>
#include <sys/utsname.h>

#include <algorithm>
#include <dirent.h>
#include <cstring>
#include <iterator>

#include "dsd/filesystem/path_utils.h"
#include "dsd/scanner/scanner.h"

namespace dsd::analysis {

namespace {

struct CategoryProbe {
  std::string id;
  std::string label;
  std::string path;  // may reference home_dir already substituted
};

bool PathExists(const std::string& path) {
  struct stat st{};
  return ::lstat(path.c_str(), &st) == 0;
}

// Measures the on-disk size of `path` using the scanner in lightweight mode
// (no tree retention, no large-file collection, does not cross filesystem
// boundaries so e.g. bind-mounted subvolumes under a cache dir are not
// misattributed to it).
uint64_t MeasureDiskUsage(const std::string& path, std::vector<dsd::PermissionError>* permission_errors_out) {
  struct stat st{};
  if (::lstat(path.c_str(), &st) != 0) return 0;

  if (S_ISREG(st.st_mode)) {
    return static_cast<uint64_t>(st.st_blocks) * 512ULL;
  }
  if (!S_ISDIR(st.st_mode)) return 0;

  dsd::scanner::ScanOptions options;
  options.cross_filesystems = false;
  options.follow_symlinks = false;
  options.collect_directory_tree = false;
  options.collect_large_files = false;
  options.retain_depth = 0;

  dsd::scanner::Scanner scanner(options);
  try {
    dsd::scanner::ScanResult result = scanner.Scan(path);
    if (permission_errors_out != nullptr) {
      std::move(result.permission_errors.begin(), result.permission_errors.end(),
                std::back_inserter(*permission_errors_out));
    }
    return result.root ? result.root->disk_bytes : 0;
  } catch (const std::exception&) {
    return 0;
  }
}

Severity SeverityForSize(uint64_t disk_bytes, uint64_t filesystem_total_bytes) {
  const double percent =
      filesystem_total_bytes > 0 ? (static_cast<double>(disk_bytes) / static_cast<double>(filesystem_total_bytes)) * 100.0 : 0.0;

  constexpr uint64_t kWarnAbsoluteBytes = 5ULL * 1024 * 1024 * 1024;    // 5 GiB
  constexpr uint64_t kCriticalAbsoluteBytes = 20ULL * 1024 * 1024 * 1024;  // 20 GiB

  if (disk_bytes >= kCriticalAbsoluteBytes || percent >= 15.0) return Severity::Critical;
  if (disk_bytes >= kWarnAbsoluteBytes || percent >= 5.0) return Severity::Warn;
  return Severity::Info;
}

constexpr uint64_t kNoiseFloorBytes = 32ULL * 1024 * 1024;  // 32 MiB: below this, don't report

void DetectOldKernels(std::vector<dsd::CategoryFinding>* out) {
  struct utsname uts{};
  std::string running_release;
  if (::uname(&uts) == 0) {
    running_release = uts.release;
  }

  DIR* boot = ::opendir("/boot");
  if (boot == nullptr) return;

  std::vector<std::string> kernel_files;
  const struct dirent* ent = nullptr;
  while ((ent = ::readdir(boot)) != nullptr) {
    std::string name = ent->d_name;
    if (name.rfind("vmlinuz-", 0) == 0) {
      kernel_files.push_back(name);
    }
  }
  ::closedir(boot);

  int old_count = 0;
  for (const auto& name : kernel_files) {
    std::string version = name.substr(std::string("vmlinuz-").size());
    if (!running_release.empty() && version != running_release) {
      ++old_count;
    }
  }

  if (old_count > 0) {
    dsd::CategoryFinding finding;
    finding.id = "old_kernels";
    finding.label = "Old kernel packages";
    finding.path = "/boot";
    finding.disk_bytes = 0;  // size not attributed; this is an inference, not a measurement
    finding.exists = true;
    finding.measured = false;
    finding.severity = Severity::Info;
    out->push_back(std::move(finding));
  }
}

}  // namespace

std::vector<dsd::CategoryFinding> DetectCategories(const std::string& home_dir,
                                                    uint64_t filesystem_total_bytes,
                                                    std::vector<dsd::PermissionError>* permission_errors_out) {
  std::vector<dsd::CategoryFinding> findings;

  std::vector<CategoryProbe> probes = {
      {"apt_cache", "APT package cache", "/var/cache/apt/archives"},
      {"dnf_cache", "DNF package cache", "/var/cache/dnf"},
      {"yum_cache", "YUM package cache", "/var/cache/yum"},
      {"pacman_cache", "Pacman package cache", "/var/cache/pacman/pkg"},
      {"systemd_journal", "systemd journal", "/var/log/journal"},
      {"var_log", "System logs (/var/log)", "/var/log"},
      {"tmp", "Temporary files (/tmp)", "/tmp"},
      {"var_tmp", "Temporary files (/var/tmp)", "/var/tmp"},
      {"docker", "Container storage (Docker)", "/var/lib/docker"},
      {"containerd", "Container storage (containerd)", "/var/lib/containerd"},
      {"flatpak_system", "Flatpak storage (system)", "/var/lib/flatpak"},
      {"snap_system", "Snap storage (system)", "/var/lib/snapd/snaps"},
  };

  if (!home_dir.empty()) {
    probes.push_back({"trash", "Trash", dsd::fsutil::JoinPath(home_dir, ".local/share/Trash")});
    probes.push_back({"thumbnails", "Thumbnail cache", dsd::fsutil::JoinPath(home_dir, ".cache/thumbnails")});
    probes.push_back({"browser_cache_chrome", "Browser cache (Chrome)", dsd::fsutil::JoinPath(home_dir, ".cache/google-chrome")});
    probes.push_back({"browser_cache_chromium", "Browser cache (Chromium)", dsd::fsutil::JoinPath(home_dir, ".cache/chromium")});
    probes.push_back({"browser_cache_firefox", "Browser cache (Firefox)", dsd::fsutil::JoinPath(home_dir, ".cache/mozilla")});
    probes.push_back({"browser_cache_brave", "Browser cache (Brave)", dsd::fsutil::JoinPath(home_dir, ".cache/BraveSoftware")});
    probes.push_back({"flatpak_user", "Flatpak storage (user)", dsd::fsutil::JoinPath(home_dir, ".local/share/flatpak")});
    probes.push_back({"snap_user", "Snap storage (user)", dsd::fsutil::JoinPath(home_dir, "snap")});
    probes.push_back({"user_cache", "User cache directory (~/.cache)", dsd::fsutil::JoinPath(home_dir, ".cache")});
  }

  for (const auto& probe : probes) {
    if (!PathExists(probe.path)) continue;

    uint64_t disk_bytes = MeasureDiskUsage(probe.path, permission_errors_out);
    if (disk_bytes < kNoiseFloorBytes) continue;

    dsd::CategoryFinding finding;
    finding.id = probe.id;
    finding.label = probe.label;
    finding.path = probe.path;
    finding.disk_bytes = disk_bytes;
    finding.exists = true;
    finding.measured = true;
    finding.severity = SeverityForSize(disk_bytes, filesystem_total_bytes);
    findings.push_back(std::move(finding));
  }

  DetectOldKernels(&findings);

  return findings;
}

}  // namespace dsd::analysis
