// SPDX-License-Identifier: MIT
// Internal (non-public) declarations shared between the three concrete
// formatter implementations and the dispatching FormatResult() entry point.
#pragma once

#include <string>

#include "dsd/output/formatter.h"
#include "dsd/types.h"

namespace dsd::output {

std::string FormatTextResult(const dsd::AnalysisResult& result, const FormatOptions& options);
std::string FormatJsonResult(const dsd::AnalysisResult& result, const FormatOptions& options);
std::string FormatMarkdownResult(const dsd::AnalysisResult& result, const FormatOptions& options);

}  // namespace dsd::output
