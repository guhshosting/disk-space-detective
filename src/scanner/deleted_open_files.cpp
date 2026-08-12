// SPDX-License-Identifier: MIT
#include "dsd/scanner/deleted_open_files.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "dsd/filesystem/path_utils.h"

namespace dsd::scanner {

namespace {

bool IsAllDigits(const std::string& s) {
  if (s.empty()) return false;
  return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

std::string ReadProcessName(const std::string& proc_root, const std::string& pid) {
  std::ifstream comm(dsd::fsutil::JoinPath(dsd::fsutil::JoinPath(proc_root, pid), "comm"));
  std::string name;
  if (comm.is_open()) {
    std::getline(comm, name);
  }
  if (name.empty()) name = "(unknown)";
  return name;
}

constexpr const char* kDeletedSuffix = " (deleted)";

}  // namespace

DeletedOpenScanOutcome ScanDeletedOpenFiles(const std::string& proc_root) {
  DeletedOpenScanOutcome outcome;

  DIR* proc_dir = ::opendir(proc_root.c_str());
  if (proc_dir == nullptr) {
    outcome.attempted = false;
    outcome.limited = true;
    return outcome;
  }
  outcome.attempted = true;
  outcome.limited = false;

  const struct dirent* pid_ent = nullptr;
  while ((pid_ent = ::readdir(proc_dir)) != nullptr) {
    const std::string pid_name = pid_ent->d_name;
    if (!IsAllDigits(pid_name)) continue;

    const std::string fd_dir_path = dsd::fsutil::JoinPath(dsd::fsutil::JoinPath(proc_root, pid_name), "fd");
    DIR* fd_dir = ::opendir(fd_dir_path.c_str());
    if (fd_dir == nullptr) {
      // Typically EACCES (not our process) or ESRCH (process exited).
      if (errno == EACCES || errno == EPERM) {
        outcome.limited = true;
      }
      continue;
    }

    const struct dirent* fd_ent = nullptr;
    while ((fd_ent = ::readdir(fd_dir)) != nullptr) {
      const std::string fd_name = fd_ent->d_name;
      if (fd_name == "." || fd_name == "..") continue;

      const std::string fd_path = dsd::fsutil::JoinPath(fd_dir_path, fd_name);
      char link_target[4096];
      const ssize_t len = ::readlink(fd_path.c_str(), link_target, sizeof(link_target) - 1);
      if (len < 0) continue;  // fd closed between readdir and readlink, or denied
      link_target[len] = '\0';
      std::string target(link_target);

      const size_t suffix_len = std::string(kDeletedSuffix).size();
      if (target.size() <= suffix_len ||
          target.compare(target.size() - suffix_len, suffix_len, kDeletedSuffix) != 0) {
        continue;
      }

      struct stat st{};
      if (::stat(fd_path.c_str(), &st) != 0) {
        continue;  // race: fd closed just now
      }

      dsd::DeletedOpenFile entry;
      entry.pid = std::atoi(pid_name.c_str());
      entry.process_name = ReadProcessName(proc_root, pid_name);
      entry.original_path = target.substr(0, target.size() - suffix_len);
      entry.size_bytes = static_cast<uint64_t>(st.st_size);
      outcome.files.push_back(std::move(entry));
    }
    ::closedir(fd_dir);
  }
  ::closedir(proc_dir);
  return outcome;
}

}  // namespace dsd::scanner
