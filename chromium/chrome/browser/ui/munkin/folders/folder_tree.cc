// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/folder_tree.h"

#include <algorithm>

namespace munkin {

std::vector<FolderPlace> GetFolderPlaces(base::span<const FolderRow> rows) {
  std::vector<FolderPlace> places;
  places.reserve(rows.size());
  for (size_t i = 0; i < rows.size(); ++i) {
    const FolderRow& row = rows[i];
    FolderPlace place;
    if (row.level && i > 0 && rows[i - 1].level) {
      place.level = std::clamp(
          *row.level, 0, std::min(places[i - 1].level + 1, kMaxFolderLevel));
      // Going back from the one before, its closed folder also has this one if
      // it's deeper.
      std::optional<size_t> closed = places[i - 1].closed_by;
      if (!closed && rows[i - 1].is_closed) {
        closed = i - 1;
      }
      if (closed && places[*closed].level < place.level) {
        place.closed_by = closed;
      }
    }
    places.push_back(place);
  }
  return places;
}

size_t GetFolderEnd(base::span<const FolderRow> rows, size_t row) {
  const std::vector<FolderPlace> places = GetFolderPlaces(rows);
  size_t end = row + 1;
  while (rows[row].level && end < rows.size() && rows[end].level &&
         places[end].level > places[row].level) {
    ++end;
  }
  return end;
}

std::optional<size_t> GetFolderParent(base::span<const FolderRow> rows,
                                      size_t row) {
  const std::vector<FolderPlace> places = GetFolderPlaces(rows);
  if (places[row].level == 0) {
    return std::nullopt;
  }
  size_t parent = row - 1;
  while (places[parent].level >= places[row].level) {
    --parent;
  }
  return parent;
}

int FitFolderLevel(base::span<const FolderRow> rows,
                   size_t row,
                   int wanted,
                   int depth) {
  const std::vector<FolderPlace> places = GetFolderPlaces(rows);
  int highest = 0;
  if (row > 0 && rows[row - 1].level) {
    // The one before may not be shown, and then it's as if its closed folder
    // was the one before.
    const size_t before = places[row - 1].closed_by.value_or(row - 1);
    highest = places[before].level + (rows[before].is_closed ? 0 : 1);
  }
  highest = std::min(highest, std::max(0, kMaxFolderLevel - depth));

  int lowest = 0;
  if (row + 1 < rows.size() && rows[row + 1].level) {
    lowest = std::min(*rows[row + 1].level, highest);
  }
  return std::clamp(wanted, lowest, highest);
}

}  // namespace munkin
