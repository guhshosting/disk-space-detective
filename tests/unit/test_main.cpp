// SPDX-License-Identifier: MIT
#include <iostream>

#include "test_framework.h"

int main() {
  using namespace dsd::testing;

  int passed = 0, failed = 0, skipped = 0;
  for (auto& test : Registry()) {
    CurrentTestFailedFlag() = false;
    std::cout << "[ RUN ] " << test.name << "\n";
    try {
      test.fn();
      if (CurrentTestFailedFlag()) {
        std::cout << "[ FAIL] " << test.name << "\n";
        ++failed;
      } else {
        std::cout << "[  OK ] " << test.name << "\n";
        ++passed;
      }
    } catch (const SkipException& e) {
      std::cout << "[ SKIP] " << test.name << " (" << e.what() << ")\n";
      ++skipped;
    } catch (const CheckFailure& e) {
      std::cout << "[ FAIL] " << test.name << ": " << e.what() << "\n";
      ++failed;
    } catch (const std::exception& e) {
      std::cout << "[ FAIL] " << test.name << ": unhandled exception: " << e.what() << "\n";
      ++failed;
    }
  }

  std::cout << "\n" << passed << " passed, " << failed << " failed, " << skipped << " skipped, "
            << Registry().size() << " total\n";
  return failed == 0 ? 0 : 1;
}
