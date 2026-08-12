// SPDX-License-Identifier: MIT
// Turns measured findings (category usage, filesystem fullness, deleted-open
// files, permission errors) into conservative, non-destructive
// recommendations. This module never suggests that deleting a specific file
// is safe — at most it points the operator at the standard, well-known
// read-only or user-confirmed tool for reviewing/reclaiming that category
// (e.g. `journalctl --disk-usage`, `apt-get clean`, `docker system df`).
#pragma once

#include <vector>

#include "dsd/types.h"

namespace dsd::recommendations {

std::vector<dsd::Recommendation> BuildRecommendations(const dsd::AnalysisResult& result);

}  // namespace dsd::recommendations
