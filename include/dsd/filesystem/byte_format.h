// SPDX-License-Identifier: MIT
// Human-readable byte formatting utilities. Pure functions, easily unit
// tested, no filesystem access.
#pragma once

#include <cstdint>
#include <string>

namespace dsd::fsutil {

// Formats a byte count using binary (1024-based) units, e.g. "142.7 GiB".
// Uses one decimal place except for the "B" unit which is exact.
std::string HumanizeBytes(uint64_t bytes);

// Parses a human size string such as "1G", "512M", "1.5GiB", "2048" (bytes)
// into an exact byte count. Accepts optional "B"/"iB" suffixes and is
// case-insensitive. Returns std::nullopt-like via throwing std::invalid_argument
// on malformed input, so callers can produce a clean CLI usage error.
uint64_t ParseSizeToBytes(const std::string& text);

}  // namespace dsd::fsutil
