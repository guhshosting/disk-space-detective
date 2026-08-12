// SPDX-License-Identifier: MIT
#include "dsd/output/color.h"

namespace dsd::output {

namespace {
const char* CodeFor(Color c) {
  switch (c) {
    case Color::Reset: return "\033[0m";
    case Color::Bold: return "\033[1m";
    case Color::Red: return "\033[31m";
    case Color::Yellow: return "\033[33m";
    case Color::Green: return "\033[32m";
    case Color::Cyan: return "\033[36m";
    case Color::Gray: return "\033[90m";
  }
  return "";
}
}  // namespace

std::string Colorize(const std::string& text, Color color, bool enabled) {
  if (!enabled) return text;
  return std::string(CodeFor(color)) + text + CodeFor(Color::Reset);
}

Color ColorForSeverity(dsd::Severity severity) {
  switch (severity) {
    case dsd::Severity::Critical: return Color::Red;
    case dsd::Severity::Warn: return Color::Yellow;
    case dsd::Severity::Info: return Color::Cyan;
  }
  return Color::Cyan;
}

}  // namespace dsd::output
