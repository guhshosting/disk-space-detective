// SPDX-License-Identifier: MIT
// Minimal ANSI color helper. Colors are only ever emitted when explicitly
// enabled by the caller (which itself checks isatty() and --no-color); this
// module does not make that decision itself so it stays trivially testable.
#pragma once

#include <string>

#include "dsd/types.h"

namespace dsd::output {

enum class Color { Reset, Bold, Red, Yellow, Green, Cyan, Gray };

// Wraps `text` in the ANSI escape sequence for `color` when `enabled` is
// true; returns `text` unmodified otherwise.
std::string Colorize(const std::string& text, Color color, bool enabled);

// Convenience: color appropriate for a severity level (Critical->Red,
// Warn->Yellow, Info->Cyan).
Color ColorForSeverity(dsd::Severity severity);

}  // namespace dsd::output
