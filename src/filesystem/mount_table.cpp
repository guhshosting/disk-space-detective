// SPDX-License-Identifier: MIT
#include "dsd/filesystem/mount_table.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace dsd::fsutil {

namespace {

// /proc/mounts encodes spaces, tabs, backslashes and newlines in paths as
// octal escapes (e.g. "\040" for a space). Decode them so mount points with
// unusual characters compare correctly against real filesystem paths.
std::string DecodeOctalEscapes(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '\\' && i + 3 < in.size() && std::isdigit(static_cast<unsigned char>(in[i + 1])) &&
        std::isdigit(static_cast<unsigned char>(in[i + 2])) &&
        std::isdigit(static_cast<unsigned char>(in[i + 3]))) {
      int value = (in[i + 1] - '0') * 64 + (in[i + 2] - '0') * 8 + (in[i + 3] - '0');
      out.push_back(static_cast<char>(value));
      i += 3;
    } else {
      out.push_back(in[i]);
    }
  }
  return out;
}

}  // namespace

MountTable MountTable::LoadFromProc() {
  std::ifstream file("/proc/mounts");
  if (!file.is_open()) {
    return MountTable{};
  }
  return ParseStream(file);
}

MountTable MountTable::ParseStream(std::istream& in) {
  MountTable table;
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty()) continue;
    std::istringstream iss(line);
    std::string source, target, fs_type, options, dump, pass;
    if (!(iss >> source >> target >> fs_type >> options)) {
      continue;  // malformed line; skip rather than abort the whole parse
    }
    iss >> dump >> pass;  // optional, ignored

    MountEntry entry;
    entry.source = DecodeOctalEscapes(source);
    entry.target = DecodeOctalEscapes(target);
    entry.fs_type = fs_type;
    entry.options = options;
    table.entries_.push_back(std::move(entry));
  }
  return table;
}

const MountEntry* MountTable::FindMountForPath(const std::string& absolute_path) const {
  const MountEntry* best = nullptr;
  size_t best_len = 0;

  for (const auto& entry : entries_) {
    const std::string& mp = entry.target;
    bool matches = false;
    if (mp == "/") {
      matches = true;
    } else if (absolute_path == mp) {
      matches = true;
    } else if (absolute_path.size() > mp.size() &&
               absolute_path.compare(0, mp.size(), mp) == 0 &&
               absolute_path[mp.size()] == '/') {
      matches = true;
    }
    if (matches && mp.size() >= best_len) {
      best_len = mp.size();
      best = &entry;
    }
  }
  return best;
}

}  // namespace dsd::fsutil
