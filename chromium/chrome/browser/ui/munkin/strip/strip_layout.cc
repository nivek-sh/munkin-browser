// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/strip_layout.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <set>

namespace munkin {

namespace {

int GetSize(const StripPage& page) {
  return page.is_whole ? kStripViewHalves : 1;
}

int GetLastOffset(base::span<const StripPage> pages) {
  return std::max(0, GetStripStart(pages, pages.size()) - kStripViewHalves);
}

// Returns whether a view that starts at `offset` shows a part of a page.
bool CutsAnyPage(base::span<const StripPage> pages, int offset) {
  for (size_t i = 0; i < pages.size(); ++i) {
    if (TouchesStripView(pages, i, offset) &&
        !IsInStripView(pages, i, offset)) {
      return true;
    }
  }
  return false;
}

// Returns the places where the view can stop.
std::set<int> GetStops(base::span<const StripPage> pages) {
  const int last = GetLastOffset(pages);
  std::set<int> stops;
  for (int offset = 0; offset <= last; ++offset) {
    if (!CutsAnyPage(pages, offset)) {
      stops.insert(offset);
    }
  }
  // A half without another one next to it can only be shown with a part of a
  // whole one.
  for (size_t i = 0; i < pages.size(); ++i) {
    if (std::ranges::none_of(
            stops, [&](int stop) { return IsInStripView(pages, i, stop); })) {
      stops.insert(std::min(GetStripStart(pages, i), last));
    }
  }
  if (stops.empty()) {
    stops.insert(0);
  }
  return stops;
}

}  // namespace

int GetStripStart(base::span<const StripPage> pages, size_t index) {
  int start = 0;
  for (const StripPage& page : pages.first(index)) {
    start += GetSize(page);
  }
  return start;
}

bool IsInStripView(base::span<const StripPage> pages,
                   size_t index,
                   int offset) {
  const int start = GetStripStart(pages, index);
  return start >= offset &&
         start + GetSize(pages[index]) <= offset + kStripViewHalves;
}

bool TouchesStripView(base::span<const StripPage> pages,
                      size_t index,
                      int offset) {
  const int start = GetStripStart(pages, index);
  return start < offset + kStripViewHalves &&
         start + GetSize(pages[index]) > offset;
}

int GetStripOffset(base::span<const StripPage> pages,
                   size_t active,
                   int offset) {
  std::optional<int> closest;
  for (const int stop : GetStops(pages)) {
    if ((active >= pages.size() || IsInStripView(pages, active, stop)) &&
        (!closest || std::abs(stop - offset) < std::abs(*closest - offset))) {
      closest = stop;
    }
  }
  return closest.value_or(0);
}

int GetNextStripOffset(base::span<const StripPage> pages, int offset) {
  const std::set<int> stops = GetStops(pages);
  const auto next = stops.upper_bound(offset);
  return next == stops.end() ? *stops.rbegin() : *next;
}

int GetPreviousStripOffset(base::span<const StripPage> pages, int offset) {
  const std::set<int> stops = GetStops(pages);
  const auto next = stops.lower_bound(offset);
  return next == stops.begin() ? *next : *std::prev(next);
}

size_t GetPageInStripView(base::span<const StripPage> pages,
                          size_t active,
                          int offset) {
  std::optional<size_t> closest;
  const auto get_distance = [active](size_t index) {
    return index > active ? index - active : active - index;
  };
  for (size_t i = 0; i < pages.size(); ++i) {
    if (IsInStripView(pages, i, offset) &&
        (!closest || get_distance(i) < get_distance(*closest))) {
      closest = i;
    }
  }
  return closest.value_or(active);
}

StripPlace GetStripPlace(int start, bool is_whole, int space, int gap) {
  // Two halves with the gap between them are as wide as the view, and there's
  // another gap until the next one. What's left if it's odd goes to the first.
  const int second = std::max(0, (space - gap) / 2);
  const int first = std::max(0, space - gap - second);
  const auto get_x = [&](int half) {
    const int views = half >= 0 ? half / 2 : (half - 1) / 2;
    return views * (space + gap) + (half - views * 2) * (first + gap);
  };
  const int x = get_x(start);
  const int end = start + GetSize(StripPage(is_whole));
  return {.x = x, .width = std::max(0, get_x(end) - gap - x)};
}

StripPlace GetStripPlace(base::span<const StripPage> pages,
                         size_t index,
                         int offset,
                         int space) {
  if (pages.size() == 1) {
    return {.x = 0, .width = space};
  }
  return GetStripPlace(GetStripStart(pages, index) - offset,
                       pages[index].is_whole, space, kStripGap);
}

}  // namespace munkin
