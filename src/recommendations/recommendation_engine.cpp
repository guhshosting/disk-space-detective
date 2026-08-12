// SPDX-License-Identifier: MIT
#include "dsd/recommendations/recommendation_engine.h"

#include <numeric>
#include <unordered_map>

#include "dsd/filesystem/byte_format.h"

namespace dsd::recommendations {

namespace {

struct HintEntry {
  std::string title;
  std::string command_hint;
  std::string detail_suffix;
};

const std::unordered_map<std::string, HintEntry>& CategoryHints() {
  static const std::unordered_map<std::string, HintEntry> kHints = {
      {"apt_cache",
       {"Review the APT package cache", "apt-get clean  (or: apt-get autoclean)",
        "This removes cached .deb files that have already been installed. It does not remove installed packages."}},
      {"dnf_cache",
       {"Review the DNF package cache", "dnf clean packages",
        "This removes cached package files that have already been installed."}},
      {"yum_cache",
       {"Review the YUM package cache", "yum clean packages",
        "This removes cached package files that have already been installed."}},
      {"pacman_cache",
       {"Review the Pacman package cache", "paccache -d  (dry run; add -r to actually remove)",
        "Review cached package versions before removing older ones."}},
      {"systemd_journal",
       {"Review systemd journal retention", "journalctl --disk-usage",
        "Journal size limits can be configured in /etc/systemd/journald.conf (SystemMaxUse=)."}},
      {"var_log", {"Review system log files", "du -sh /var/log/*", "Look for unusually large or rotated-but-not-compressed logs."}},
      {"tmp", {"Review temporary files", "ls -lah /tmp", "Files here are normally safe to lose on reboot, but confirm nothing important is stored there."}},
      {"var_tmp", {"Review temporary files", "ls -lah /var/tmp", "/var/tmp persists across reboots; confirm contents before removing anything."}},
      {"docker", {"Review Docker storage usage", "docker system df -v", "Shows images, containers, and volumes consuming space; use `docker system prune` interactively only after review."}},
      {"containerd", {"Review containerd storage usage", "crictl imagefs-info  (or your container runtime's usage tool)", "Inspect unused images/layers before removing anything."}},
      {"flatpak_system", {"Review Flatpak installations", "flatpak uninstall --unused", "Lists and removes only runtimes/extensions no longer required by any installed app."}},
      {"flatpak_user", {"Review user Flatpak installations", "flatpak uninstall --unused", "Lists and removes only runtimes/extensions no longer required by any installed app."}},
      {"snap_system", {"Review installed Snap revisions", "snap list --all", "Old, disabled snap revisions can often be removed with `snap remove <name> --revision=<rev>` after review."}},
      {"snap_user", {"Review user snap data", "du -sh ~/snap/*", "Per-app snap data directories; review before removing."}},
      {"trash", {"Empty the desktop trash/recycle bin", "gio trash --empty  (or your file manager's Empty Trash)", "Trash contents are typically safe to delete but are left for you to confirm."}},
      {"thumbnails", {"Clear the thumbnail cache", "rm -rf ~/.cache/thumbnails/*  (regenerated automatically)", "Thumbnails regenerate automatically; still, this is left for you to run manually."}},
      {"browser_cache_chrome", {"Review browser cache (Chrome)", "Use chrome://settings/clearBrowserData", "Browser caches regenerate automatically but may include site data you want to keep."}},
      {"browser_cache_chromium", {"Review browser cache (Chromium)", "Use chrome://settings/clearBrowserData", "Browser caches regenerate automatically but may include site data you want to keep."}},
      {"browser_cache_firefox", {"Review browser cache (Firefox)", "Use about:preferences#privacy -> Cookies and Site Data -> Clear Data", "Browser caches regenerate automatically but may include site data you want to keep."}},
      {"browser_cache_brave", {"Review browser cache (Brave)", "Use brave://settings/clearBrowserData", "Browser caches regenerate automatically but may include site data you want to keep."}},
      {"user_cache", {"Review your user cache directory", "du -sh ~/.cache/*", "Most subdirectories here are regenerable application caches, but review before removing."}},
  };
  return kHints;
}

}  // namespace

std::vector<dsd::Recommendation> BuildRecommendations(const dsd::AnalysisResult& result) {
  std::vector<dsd::Recommendation> recs;
  const auto& hints = CategoryHints();

  for (const auto& finding : result.categories) {
    if (!finding.exists) continue;

    if (finding.id == "old_kernels") {
      dsd::Recommendation rec;
      rec.title = "Review old kernel packages";
      rec.command_hint = "dpkg --list 'linux-image-*'  (Debian/Ubuntu)  or  dnf list installed 'kernel*'  (Fedora/RHEL)";
      rec.detail = "One or more installed kernels do not match the currently running kernel ("
                    "uname -r). Unused old kernels can often be removed with your package "
                    "manager's autoremove feature, but this tool does not do so automatically.";
      rec.severity = Severity::Info;
      rec.implies_deletion = false;
      recs.push_back(std::move(rec));
      continue;
    }

    if (finding.disk_bytes == 0) continue;

    auto it = hints.find(finding.id);
    if (it == hints.end()) continue;

    dsd::Recommendation rec;
    rec.title = it->second.title;
    rec.command_hint = it->second.command_hint;
    rec.detail = finding.label + " is using " + dsd::fsutil::HumanizeBytes(finding.disk_bytes) +
                 " at " + finding.path + ". " + it->second.detail_suffix + " No files were modified by this analysis.";
    rec.severity = finding.severity;
    rec.implies_deletion = false;
    recs.push_back(std::move(rec));
  }

  if (!result.permission_errors.empty()) {
    dsd::Recommendation rec;
    rec.title = "Some directories could not be fully analyzed";
    rec.command_hint = "sudo disk-space-detective analyze " + result.requested_path;
    rec.detail = std::to_string(result.permission_errors.size()) +
                 " path(s) could not be read due to permission restrictions, so reported "
                 "sizes may be understated. Re-run with elevated privileges for a complete picture.";
    rec.severity = Severity::Info;
    rec.implies_deletion = false;
    recs.push_back(std::move(rec));
  }

  if (!result.deleted_open_files.empty()) {
    const uint64_t total = std::accumulate(
        result.deleted_open_files.begin(), result.deleted_open_files.end(), uint64_t{0},
        [](uint64_t sum, const auto& f) { return sum + f.size_bytes; });
    dsd::Recommendation rec;
    rec.title = "Deleted-but-open files are holding disk space";
    rec.command_hint = "lsof +L1   (lists open files with a link count of 0)";
    rec.detail = dsd::fsutil::HumanizeBytes(total) +
                 " is held by files that were deleted but are still open in a running process. "
                 "Disk space will be reclaimed automatically once those processes close the files "
                 "(e.g. by restarting the affected application or service).";
    rec.severity = Severity::Info;
    rec.implies_deletion = false;
    recs.push_back(std::move(rec));
  }

  if (result.filesystem.usage_percent >= 90.0) {
    dsd::Recommendation rec;
    rec.title = "Filesystem is critically full";
    rec.detail = "The filesystem mounted at " + result.filesystem.mount_point + " is at " +
                 std::to_string(static_cast<int>(result.filesystem.usage_percent + 0.5)) +
                 "% capacity. Consider freeing space soon to avoid write failures or service disruption.";
    rec.severity = Severity::Critical;
    rec.implies_deletion = false;
    recs.push_back(std::move(rec));
  } else if (result.filesystem.usage_percent >= 75.0) {
    dsd::Recommendation rec;
    rec.title = "Filesystem usage is elevated";
    rec.detail = "The filesystem mounted at " + result.filesystem.mount_point + " is at " +
                 std::to_string(static_cast<int>(result.filesystem.usage_percent + 0.5)) +
                 "% capacity. Monitor usage and review the categories above.";
    rec.severity = Severity::Warn;
    rec.implies_deletion = false;
    recs.push_back(std::move(rec));
  }

  return recs;
}

}  // namespace dsd::recommendations
