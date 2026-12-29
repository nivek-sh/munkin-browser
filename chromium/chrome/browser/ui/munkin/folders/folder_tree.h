// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_TREE_H_
#define CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_TREE_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "base/containers/span.h"

namespace munkin {

// Folders are the tab groups of Chromium, which can't have others inside. So
// what's inside another one is after it in the list with a higher level, like
// in an outline.

inline constexpr int kMaxFolderLevel = 4;

// One of the things in the list of a space.
struct FolderRow {
  // The level that it was given. Without a value, it isn't a folder but what's
  // between them.
  std::optional<int> level;
  bool is_closed = false;
};

struct FolderPlace {
  // The level that it can have, given the ones before.
  int level = 0;
  // The outermost of the closed folders that it's in, if there are any.
  std::optional<size_t> closed_by;
};

std::vector<FolderPlace> GetFolderPlaces(base::span<const FolderRow> rows);

// Returns the row after the last folder that's inside the one at `row`.
size_t GetFolderEnd(base::span<const FolderRow> rows, size_t row);

// Returns the folder that the one at `row` is inside of.
std::optional<size_t> GetFolderParent(base::span<const FolderRow> rows,
                                      size_t row);

// Returns the closest level to `wanted` that the folder at `row` can have where
// it is, without taking the ones after it from the one that they're in. What's
// inside it, which isn't in `rows`, has `depth` levels. It can't enter a closed
// folder.
int FitFolderLevel(base::span<const FolderRow> rows,
                   size_t row,
                   int wanted,
                   int depth);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_TREE_H_
