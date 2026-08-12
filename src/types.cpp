// SPDX-License-Identifier: MIT
#include "dsd/types.h"

namespace dsd {

std::string SeverityToString(Severity s) {
  switch (s) {
    case Severity::Info: return "INFO";
    case Severity::Warn: return "WARN";
    case Severity::Critical: return "CRITICAL";
  }
  return "INFO";
}

}  // namespace dsd
