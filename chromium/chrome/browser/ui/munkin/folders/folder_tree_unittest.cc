// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/folder_tree.h"

#include <vector>

#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

namespace {

constexpr FolderRow kTab;

FolderRow Open(int level) {
  return {.level = level};
}

FolderRow Closed(int level) {
  return {.level = level, .is_closed = true};
}

std::vector<int> GetLevels(const std::vector<FolderRow>& rows) {
  std::vector<int> levels;
  for (const FolderPlace& place : GetFolderPlaces(rows)) {
    levels.push_back(place.level);
  }
  return levels;
}

}  // namespace

TEST(FolderTreeTest, KeepsLevelsThatFollowTheirParent) {
  EXPECT_EQ(GetLevels({Open(0), Open(1), Open(2), Open(1), Open(0)}),
            (std::vector<int>{0, 1, 2, 1, 0}));
}

TEST(FolderTreeTest, FolderWithoutParentIsAtTheTop) {
  EXPECT_EQ(GetLevels({Open(1)}), (std::vector<int>{0}));
  EXPECT_EQ(GetLevels({Open(0), kTab, Open(1)}), (std::vector<int>{0, 0, 0}));
}

TEST(FolderTreeTest, LevelsDontSkip) {
  EXPECT_EQ(GetLevels({Open(0), Open(3), Open(3)}),
            (std::vector<int>{0, 1, 2}));
}

TEST(FolderTreeTest, LevelsHaveALimit) {
  const std::vector<FolderRow> rows(8, Open(9));
  EXPECT_EQ(GetLevels(rows).back(), kMaxFolderLevel);
}

TEST(FolderTreeTest, ClosedFolderHidesWhatIsInside) {
  const std::vector<FolderPlace> places =
      GetFolderPlaces(std::vector<FolderRow>{Open(0), Closed(1), Open(2),
                                             Closed(3), Open(4), Open(1)});
  EXPECT_FALSE(places[0].closed_by);
  EXPECT_FALSE(places[1].closed_by);
  EXPECT_EQ(places[2].closed_by, 1u);
  EXPECT_EQ(places[3].closed_by, 1u);
  EXPECT_EQ(places[4].closed_by, 1u);
  EXPECT_FALSE(places[5].closed_by);
}

TEST(FolderTreeTest, OutermostClosedFolderIsTheOneThatCounts) {
  const std::vector<FolderPlace> places = GetFolderPlaces(
      std::vector<FolderRow>{Closed(0), Closed(1), Open(2), Open(0)});
  EXPECT_EQ(places[1].closed_by, 0u);
  EXPECT_EQ(places[2].closed_by, 0u);
  EXPECT_FALSE(places[3].closed_by);
}

TEST(FolderTreeTest, FindsTheEnd) {
  const std::vector<FolderRow> rows = {Open(0), Open(1), Open(2),
                                       Open(1), Open(0), kTab};
  EXPECT_EQ(GetFolderEnd(rows, 0), 4u);
  EXPECT_EQ(GetFolderEnd(rows, 1), 3u);
  EXPECT_EQ(GetFolderEnd(rows, 2), 3u);
  EXPECT_EQ(GetFolderEnd(rows, 4), 5u);
  EXPECT_EQ(GetFolderEnd(rows, 5), 6u);
}

TEST(FolderTreeTest, FindsTheParent) {
  const std::vector<FolderRow> rows = {Open(0), Open(1), Open(2), Open(1)};
  EXPECT_FALSE(GetFolderParent(rows, 0));
  EXPECT_EQ(GetFolderParent(rows, 1), 0u);
  EXPECT_EQ(GetFolderParent(rows, 2), 1u);
  EXPECT_EQ(GetFolderParent(rows, 3), 0u);
}

TEST(FolderTreeTest, FitsBetweenItsNeighbours) {
  // It can enter the one before, and no more.
  EXPECT_EQ(FitFolderLevel(std::vector<FolderRow>{Open(0), Open(0)}, 1, 5, 0),
            1);
  // Nothing goes inside a tab.
  EXPECT_EQ(FitFolderLevel(std::vector<FolderRow>{kTab, Open(0)}, 1, 1, 0), 0);
  // The one after would end up inside it.
  EXPECT_EQ(FitFolderLevel(std::vector<FolderRow>{Open(0), Open(0), Open(1)}, 1,
                           0, 0),
            1);
}

TEST(FolderTreeTest, DoesntEnterAClosedFolder) {
  EXPECT_EQ(FitFolderLevel(std::vector<FolderRow>{Closed(0), Open(0)}, 1, 1, 0),
            0);
  // Not even after the ones that it hides.
  EXPECT_EQ(FitFolderLevel(std::vector<FolderRow>{Closed(0), Open(1), Open(0)},
                           2, 2, 0),
            0);
}

TEST(FolderTreeTest, LeavesRoomForWhatIsInside) {
  const std::vector<FolderRow> rows = {Open(0), Open(1), Open(2), Open(0)};
  EXPECT_EQ(FitFolderLevel(rows, 3, 3, 0), 3);
  EXPECT_EQ(FitFolderLevel(rows, 3, 3, 2), 2);
}

}  // namespace munkin
