// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/usage_gaps.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

namespace {

const base::Time kNow = base::Time::FromSecondsSinceUnixEpoch(1800000000);

TEST(UsageGapsTest, CountsTheTimeWithoutGaps) {
  EXPECT_EQ(base::Days(3), GetUnusedTime({}, kNow - base::Days(3), kNow));
}

TEST(UsageGapsTest, DoesNotCountGaps) {
  const std::vector<UsageGap> gaps = {
      {.start = kNow - base::Days(20), .end = kNow - base::Days(10)},
      {.start = kNow - base::Days(5), .end = kNow - base::Days(3)}};
  EXPECT_EQ(base::Days(13), GetUnusedTime(gaps, kNow - base::Days(25), kNow));
  EXPECT_EQ(base::Days(4), GetUnusedTime(gaps, kNow - base::Days(6), kNow));
  EXPECT_EQ(base::Days(2), GetUnusedTime(gaps, kNow - base::Days(2), kNow));
}

TEST(UsageGapsTest, OnlyCountsThePartAfterTheLastUse) {
  const std::vector<UsageGap> gaps = {
      {.start = kNow - base::Days(20), .end = kNow - base::Days(10)}};
  EXPECT_EQ(base::Days(10), GetUnusedTime(gaps, kNow - base::Days(15), kNow));
}

TEST(UsageGapsTest, IsNeverNegative) {
  // The clock may have been changed.
  EXPECT_EQ(base::TimeDelta(), GetUnusedTime({}, kNow + base::Days(1), kNow));
}

TEST(UsageGapsTest, AddsOnlyLongGaps) {
  std::vector<UsageGap> gaps;
  AddUsageGap(gaps, kNow - base::Hours(12), kNow);
  AddUsageGap(gaps, kNow + base::Hours(12), kNow);
  EXPECT_TRUE(gaps.empty());
  AddUsageGap(gaps, kNow - base::Days(2), kNow);
  ASSERT_EQ(1u, gaps.size());
  EXPECT_EQ(kNow - base::Days(2), gaps[0].start);
  EXPECT_EQ(kNow, gaps[0].end);
}

TEST(UsageGapsTest, StartsToCountTheFirstTime) {
  std::vector<UsageGap> gaps;
  AddUsageGap(gaps, base::Time(), kNow);
  EXPECT_EQ(base::Days(1),
            GetUnusedTime(gaps, kNow - base::Days(300), kNow + base::Days(1)));
}

TEST(UsageGapsTest, ForgetsTheOldestGaps) {
  std::vector<UsageGap> gaps;
  for (int i = 0; i < 200; ++i) {
    AddUsageGap(gaps, kNow + base::Days(i * 3), kNow + base::Days(i * 3 + 2));
  }
  EXPECT_LT(gaps.size(), 100u);
  EXPECT_EQ(kNow + base::Days(199 * 3 + 2), gaps.back().end);
}

}  // namespace

}  // namespace munkin
