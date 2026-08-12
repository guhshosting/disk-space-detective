// SPDX-License-Identifier: MIT
#include "dsd/filesystem/byte_format.h"

#include "test_framework.h"

using dsd::fsutil::HumanizeBytes;
using dsd::fsutil::ParseSizeToBytes;

TEST_CASE("HumanizeBytes: zero and small values") {
  CHECK(HumanizeBytes(0) == "0 B");
  CHECK(HumanizeBytes(1) == "1 B");
  CHECK(HumanizeBytes(1023) == "1023 B");
}

TEST_CASE("HumanizeBytes: binary unit boundaries") {
  CHECK(HumanizeBytes(1024) == "1.0 KiB");
  CHECK(HumanizeBytes(1536) == "1.5 KiB");
  CHECK(HumanizeBytes(1024ULL * 1024) == "1.0 MiB");
  CHECK(HumanizeBytes(1024ULL * 1024 * 1024) == "1.0 GiB");
  CHECK(HumanizeBytes(1024ULL * 1024 * 1024 * 1024) == "1.0 TiB");
}

TEST_CASE("HumanizeBytes: large value does not overflow or crash") {
  const uint64_t huge = 18446744073709551615ULL;  // UINT64_MAX
  const std::string formatted = HumanizeBytes(huge);
  CHECK(!formatted.empty());
  CHECK(formatted.find("iB") != std::string::npos);
}

TEST_CASE("ParseSizeToBytes: plain byte counts") {
  CHECK(ParseSizeToBytes("0") == 0);
  CHECK(ParseSizeToBytes("100") == 100);
  CHECK(ParseSizeToBytes("100B") == 100);
}

TEST_CASE("ParseSizeToBytes: binary-unit suffixes") {
  CHECK(ParseSizeToBytes("1K") == 1024ULL);
  CHECK(ParseSizeToBytes("1KiB") == 1024ULL);
  CHECK(ParseSizeToBytes("1M") == 1024ULL * 1024);
  CHECK(ParseSizeToBytes("1G") == 1024ULL * 1024 * 1024);
  CHECK(ParseSizeToBytes("1T") == 1024ULL * 1024 * 1024 * 1024);
}

TEST_CASE("ParseSizeToBytes: fractional and case-insensitive input") {
  CHECK(ParseSizeToBytes("1.5G") == static_cast<uint64_t>(1.5 * 1024 * 1024 * 1024));
  CHECK(ParseSizeToBytes("1g") == 1024ULL * 1024 * 1024);
  CHECK(ParseSizeToBytes("2gib") == 2ULL * 1024 * 1024 * 1024);
}

TEST_CASE("ParseSizeToBytes: malformed input throws") {
  bool threw = false;
  try {
    ParseSizeToBytes("not-a-size");
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);

  threw = false;
  try {
    ParseSizeToBytes("");
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  CHECK(threw);

  threw = false;
  try {
    ParseSizeToBytes("-5G");
  } catch (const std::invalid_argument&) {
    threw = true;
  } catch (const std::exception&) {
    threw = true;  // any rejection is acceptable; negative sizes are invalid
  }
  CHECK(threw);
}
