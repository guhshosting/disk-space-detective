// SPDX-License-Identifier: MIT
// A tiny, dependency-free unit test framework. Deliberately minimal: this
// project avoids pulling in GoogleTest/Catch2 to keep the dependency
// footprint at zero, per the project's "avoid unnecessary external
// dependencies" philosophy. Provides TEST_CASE, CHECK (non-fatal), REQUIRE
// (fatal, throws to abort the current test), and SKIP (marks the test
// skipped rather than failed — used for environment-dependent behavior).
#pragma once

#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace dsd::testing {

struct TestCase {
  std::string name;
  std::function<void()> fn;
};

struct SkipException : public std::exception {
  explicit SkipException(std::string reason) : reason(std::move(reason)) {}
  std::string reason;
  const char* what() const noexcept override { return reason.c_str(); }
};

struct CheckFailure : public std::exception {
  explicit CheckFailure(std::string msg) : msg(std::move(msg)) {}
  std::string msg;
  const char* what() const noexcept override { return msg.c_str(); }
};

inline std::vector<TestCase>& Registry() {
  static std::vector<TestCase> tests;
  return tests;
}

struct Registrar {
  Registrar(const std::string& name, std::function<void()> fn) { Registry().push_back({name, std::move(fn)}); }
};

// Set by a test body when a CHECK() fails, so the test can continue running
// (unlike REQUIRE) but still be reported as failed overall.
inline bool& CurrentTestFailedFlag() {
  static bool flag = false;
  return flag;
}

}  // namespace dsd::testing

#define DSD_CONCAT_INNER(a, b) a##b
#define DSD_CONCAT(a, b) DSD_CONCAT_INNER(a, b)

#define TEST_CASE(name)                                                                          \
  static void DSD_CONCAT(dsd_test_fn_, __LINE__)();                                               \
  static ::dsd::testing::Registrar DSD_CONCAT(dsd_test_reg_, __LINE__)(                           \
      name, DSD_CONCAT(dsd_test_fn_, __LINE__));                                                  \
  static void DSD_CONCAT(dsd_test_fn_, __LINE__)()

#define REQUIRE(expr)                                                                            \
  do {                                                                                            \
    if (!(expr)) {                                                                                \
      std::ostringstream oss;                                                                     \
      oss << "REQUIRE failed at " << __FILE__ << ":" << __LINE__ << ": " #expr;                   \
      throw ::dsd::testing::CheckFailure(oss.str());                                              \
    }                                                                                              \
  } while (0)

#define CHECK(expr)                                                                               \
  do {                                                                                             \
    if (!(expr)) {                                                                                 \
      std::cerr << "    CHECK failed at " << __FILE__ << ":" << __LINE__ << ": " #expr << "\n";    \
      ::dsd::testing::CurrentTestFailedFlag() = true;                                              \
    }                                                                                               \
  } while (0)

#define SKIP(reason) throw ::dsd::testing::SkipException(reason)
