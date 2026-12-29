// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/strip_layout.h"

#include <string_view>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

namespace {

constexpr int kSpace = 1206;

// Makes the pages that `text` says, with an "h" for each half and a "w" for
// each whole one.
std::vector<StripPage> Pages(std::string_view text) {
  std::vector<StripPage> pages;
  for (const char size : text) {
    pages.push_back({.is_whole = size == 'w'});
  }
  return pages;
}

StripPlace Place(std::string_view text, size_t index, int offset) {
  return GetStripPlace(Pages(text), index, offset, kSpace);
}

}  // namespace

TEST(StripLayoutTest, OnePageTakesTheView) {
  EXPECT_EQ(Place("h", 0, 0), (StripPlace{0, kSpace}));
  EXPECT_EQ(Place("w", 0, 0), (StripPlace{0, kSpace}));
  EXPECT_EQ(GetStripOffset(Pages("h"), 0, 0), 0);
}

TEST(StripLayoutTest, TwoHalvesFillTheView) {
  EXPECT_EQ(Place("hh", 0, 0), (StripPlace{0, 600}));
  EXPECT_EQ(Place("hh", 1, 0), (StripPlace{606, 600}));

  // The pixel that can't be shared doesn't leave a hole.
  const std::vector<StripPage> pages = Pages("hhhh");
  for (int offset = 0; offset <= 2; ++offset) {
    const StripPlace first = GetStripPlace(pages, offset, offset, kSpace + 1);
    const StripPlace second =
        GetStripPlace(pages, offset + 1, offset, kSpace + 1);
    EXPECT_EQ(first.x, 0);
    EXPECT_EQ(second.x, first.width + kStripGap);
    EXPECT_EQ(second.x + second.width, kSpace + 1);
  }
}

TEST(StripLayoutTest, OpeningAnotherPageDoesNotChangeTheRest) {
  EXPECT_EQ(Place("hh", 0, 0), Place("hhhhh", 0, 0));
  EXPECT_EQ(Place("hh", 1, 0), Place("hhhhh", 1, 0));
}

TEST(StripLayoutTest, WholePagesTakeTheView) {
  EXPECT_EQ(Place("hwh", 1, 1), (StripPlace{0, kSpace}));
  EXPECT_EQ(Place("hwh", 0, 1), (StripPlace{-606, 600}));
  EXPECT_EQ(Place("hwh", 2, 1), (StripPlace{kSpace + kStripGap, 600}));
}

TEST(StripLayoutTest, MovesAsLittleAsPossible) {
  const std::vector<StripPage> pages = Pages("hhhhh");
  // The first two are already shown.
  EXPECT_EQ(GetStripOffset(pages, 0, 0), 0);
  EXPECT_EQ(GetStripOffset(pages, 1, 0), 0);
  EXPECT_EQ(GetStripOffset(pages, 2, 0), 1);
  EXPECT_EQ(GetStripOffset(pages, 1, 1), 1);
  EXPECT_EQ(GetStripOffset(pages, 0, 1), 0);
  EXPECT_EQ(GetStripOffset(pages, 4, 0), 3);
  // There can be fewer pages than before.
  EXPECT_EQ(GetStripOffset(Pages("hh"), 1, 3), 0);
}

TEST(StripLayoutTest, ShowsWholePagesComplete) {
  const std::vector<StripPage> pages = Pages("hwh");
  EXPECT_EQ(GetStripOffset(pages, 1, 0), 1);
  EXPECT_EQ(GetStripOffset(pages, 1, 2), 1);
  EXPECT_EQ(GetStripOffset(pages, 2, 1), 2);
}

TEST(StripLayoutTest, MovesAsMuchAsWhatComesNeeds) {
  // Returns all the places where the view stops, going forward.
  const auto get_stops = [](std::string_view text) {
    const std::vector<StripPage> pages = Pages(text);
    std::vector<int> stops = {0};
    while (GetNextStripOffset(pages, stops.back()) != stops.back()) {
      stops.push_back(GetNextStripOffset(pages, stops.back()));
      EXPECT_EQ(GetPreviousStripOffset(pages, stops.back()),
                stops[stops.size() - 2])
          << text;
    }
    return stops;
  };
  EXPECT_EQ(get_stops("h"), std::vector<int>({0}));
  EXPECT_EQ(get_stops("hhhh"), std::vector<int>({0, 1, 2}));
  EXPECT_EQ(get_stops("www"), std::vector<int>({0, 2, 4}));
  // From a whole one to the two halves after it at once.
  EXPECT_EQ(get_stops("whh"), std::vector<int>({0, 2}));
  EXPECT_EQ(get_stops("hhw"), std::vector<int>({0, 2}));
  EXPECT_EQ(get_stops("whhhw"), std::vector<int>({0, 2, 3, 5}));
  // The halves here are always next to a part of a whole one.
  EXPECT_EQ(get_stops("wh"), std::vector<int>({0, 1}));
  EXPECT_EQ(get_stops("hwh"), std::vector<int>({0, 1, 2}));
  EXPECT_EQ(get_stops("whw"), std::vector<int>({0, 2, 3}));

  EXPECT_EQ(GetPreviousStripOffset(Pages("hhhh"), 0), 0);
}

TEST(StripLayoutTest, AlwaysHasAPageToUse) {
  for (const std::string_view text :
       {"h", "hh", "wh", "hwh", "wwhw", "hhwhw"}) {
    const std::vector<StripPage> pages = Pages(text);
    int offset = 0;
    while (true) {
      EXPECT_TRUE(IsInStripView(
          pages, GetPageInStripView(pages, /*active=*/0, offset), offset))
          << text << " at " << offset;
      const int next = GetNextStripOffset(pages, offset);
      if (next == offset) {
        break;
      }
      offset = next;
    }
    EXPECT_TRUE(IsInStripView(pages, pages.size() - 1, offset)) << text;
  }
}

TEST(StripLayoutTest, KeepsUsingThePageIfItIsStillShown) {
  EXPECT_EQ(GetPageInStripView(Pages("hhhh"), 1, 0), 1u);
  EXPECT_EQ(GetPageInStripView(Pages("hhhh"), 1, 1), 1u);
  EXPECT_EQ(GetPageInStripView(Pages("hhhh"), 1, 2), 2u);
  EXPECT_EQ(GetPageInStripView(Pages("hhhh"), 3, 0), 1u);
}

TEST(StripLayoutTest, KnowsWhatIsInView) {
  const std::vector<StripPage> pages = Pages("hwh");
  EXPECT_TRUE(IsInStripView(pages, 0, 0));
  EXPECT_FALSE(IsInStripView(pages, 1, 0));
  EXPECT_TRUE(TouchesStripView(pages, 1, 0));
  EXPECT_FALSE(TouchesStripView(pages, 2, 0));
  EXPECT_FALSE(TouchesStripView(pages, 0, 1));
}

}  // namespace munkin
