// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/usage_gaps.h"

#include <algorithm>

namespace munkin {

namespace {

constexpr base::TimeDelta kMinGap = base::Days(1);
constexpr size_t kMaxGaps = 50;

}  // namespace

void AddUsageGap(std::vector<UsageGap>& gaps,
                 base::Time last_seen,
                 base::Time now) {
  if (now - last_seen < kMinGap) {
    return;
  }
  gaps.push_back({.start = last_seen, .end = now});
  if (gaps.size() > kMaxGaps) {
    gaps.erase(gaps.begin());
  }
}

base::TimeDelta GetUnusedTime(const std::vector<UsageGap>& gaps,
                              base::Time last_used,
                              base::Time now) {
  base::TimeDelta unused = now - last_used;
  for (const UsageGap& gap : gaps) {
    const base::Time start = std::max(gap.start, last_used);
    const base::Time end = std::min(gap.end, now);
    if (start < end) {
      unused -= end - start;
    }
  }
  return std::max(unused, base::TimeDelta());
}

}  // namespace munkin
