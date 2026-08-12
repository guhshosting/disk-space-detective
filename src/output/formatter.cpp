// SPDX-License-Identifier: MIT
#include "dsd/output/formatter.h"

#include "formatters_internal.h"

namespace dsd::output {

std::string FormatResult(const dsd::AnalysisResult& result, const FormatOptions& options) {
  switch (options.format) {
    case Format::Json: return FormatJsonResult(result, options);
    case Format::Markdown: return FormatMarkdownResult(result, options);
    case Format::Text: default: return FormatTextResult(result, options);
  }
}

}  // namespace dsd::output
