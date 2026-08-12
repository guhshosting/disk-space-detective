// SPDX-License-Identifier: MIT
#include "dsd/filesystem/byte_format.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <stdexcept>

namespace dsd::fsutil {

std::string HumanizeBytes(uint64_t bytes) {
  static constexpr std::array<const char*, 7> kUnits = {
      "B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};

  if (bytes < 1024) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%llu B",
                  static_cast<unsigned long long>(bytes));
    return std::string(buf);
  }

  double value = static_cast<double>(bytes);
  size_t unit_index = 0;
  while (value >= 1024.0 && unit_index < kUnits.size() - 1) {
    value /= 1024.0;
    ++unit_index;
  }

  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.1f %s", value, kUnits[unit_index]);
  return std::string(buf);
}

namespace {

uint64_t UnitMultiplier(const std::string& unit) {
  // Normalize to lowercase.
  std::string u;
  u.reserve(unit.size());
  std::transform(unit.begin(), unit.end(), std::back_inserter(u),
                 [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });

  if (u.empty() || u == "b") return 1ULL;
  if (u == "k" || u == "kb" || u == "kib") return 1024ULL;
  if (u == "m" || u == "mb" || u == "mib") return 1024ULL * 1024ULL;
  if (u == "g" || u == "gb" || u == "gib") return 1024ULL * 1024ULL * 1024ULL;
  if (u == "t" || u == "tb" || u == "tib") return 1024ULL * 1024ULL * 1024ULL * 1024ULL;
  if (u == "p" || u == "pb" || u == "pib")
    return 1024ULL * 1024ULL * 1024ULL * 1024ULL * 1024ULL;

  throw std::invalid_argument("unrecognized size unit: '" + unit + "'");
}

}  // namespace

uint64_t ParseSizeToBytes(const std::string& text) {
  if (text.empty()) {
    throw std::invalid_argument("empty size value");
  }

  size_t i = 0;
  // Skip leading whitespace.
  while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;

  size_t num_start = i;
  bool seen_digit = false;
  bool seen_dot = false;
  while (i < text.size()) {
    char c = text[i];
    if (std::isdigit(static_cast<unsigned char>(c))) {
      seen_digit = true;
      ++i;
    } else if (c == '.' && !seen_dot) {
      seen_dot = true;
      ++i;
    } else {
      break;
    }
  }

  if (!seen_digit) {
    throw std::invalid_argument("size value must start with a number: '" + text + "'");
  }

  std::string number_part = text.substr(num_start, i - num_start);
  std::string unit_part = text.substr(i);
  // Trim whitespace from unit part.
  size_t unit_begin = unit_part.find_first_not_of(" \t");
  size_t unit_end = unit_part.find_last_not_of(" \t");
  if (unit_begin == std::string::npos) {
    unit_part.clear();
  } else {
    unit_part = unit_part.substr(unit_begin, unit_end - unit_begin + 1);
  }

  double value = 0.0;
  try {
    value = std::stod(number_part);
  } catch (const std::exception&) {
    throw std::invalid_argument("invalid numeric size: '" + text + "'");
  }
  if (value < 0.0) {
    throw std::invalid_argument("size cannot be negative: '" + text + "'");
  }

  uint64_t multiplier = UnitMultiplier(unit_part);
  double result = value * static_cast<double>(multiplier);
  if (result < 0.0 || result > static_cast<double>(UINT64_MAX)) {
    throw std::invalid_argument("size value out of range: '" + text + "'");
  }
  return static_cast<uint64_t>(result);
}

}  // namespace dsd::fsutil
