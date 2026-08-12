// SPDX-License-Identifier: MIT
// Output formatting layer. Three formats are supported: text (human,
// colorized when appropriate), json (machine-readable, structured), and
// markdown (for pasting into issues/docs). Each formatter is a pure
// function over AnalysisResult plus a small set of presentation options —
// no formatter touches the filesystem.
#pragma once

#include <string>

#include "dsd/types.h"

namespace dsd::output {

enum class Format { Text, Json, Markdown };

// Controls which sections a text/markdown report includes. JSON output is
// always fully structured regardless of mode (empty arrays are used for
// sections that were not collected).
enum class ReportMode { Analyze, Largest, Files, Report };

struct FormatOptions {
  Format format = Format::Text;
  ReportMode mode = ReportMode::Analyze;
  bool color_enabled = false;
  bool verbose = false;
  bool quiet = false;
};

std::string FormatResult(const dsd::AnalysisResult& result, const FormatOptions& options);

}  // namespace dsd::output
