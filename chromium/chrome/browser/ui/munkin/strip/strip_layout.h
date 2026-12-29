// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_LAYOUT_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_LAYOUT_H_

#include <stddef.h>

#include <vector>

#include "base/containers/span.h"

namespace munkin {

// Where the pages of a strip go. They're one after another, and the window
// shows a part of them, which is its view. Everything is measured in halves of
// it: each page takes one or two. The view goes from one group of whole pages
// to the next one, so it moves as much as what comes needs, and it only stops
// with a page cut when a half has no other one to share the view with.

inline constexpr int kStripViewHalves = 2;

// What's between two pages.
inline constexpr int kStripGap = 6;

struct StripPage {
  bool is_whole = false;
};

// Returns the half where the page at `index` starts.
int GetStripStart(base::span<const StripPage> pages, size_t index);

// Returns whether the whole page at `index` is shown in a view that starts at
// the half `offset`, and whether any of it is.
bool IsInStripView(base::span<const StripPage> pages, size_t index, int offset);
bool TouchesStripView(base::span<const StripPage> pages,
                      size_t index,
                      int offset);

// Returns the closest place to `offset` where the view can stop and show the
// whole page at `active`.
int GetStripOffset(base::span<const StripPage> pages,
                   size_t active,
                   int offset);

// Returns the next place where the view can stop after `offset`, or before it.
// It's the same one if there are no more.
int GetNextStripOffset(base::span<const StripPage> pages, int offset);
int GetPreviousStripOffset(base::span<const StripPage> pages, int offset);

// Returns the page to use when the view moves to `offset`, which is the closest
// one to `active` among the ones that are whole in it.
size_t GetPageInStripView(base::span<const StripPage> pages,
                          size_t active,
                          int offset);

// Where a page is in pixels, from the start of the view.
struct StripPlace {
  bool operator==(const StripPlace&) const = default;

  int x = 0;
  int width = 0;
};

// Returns where a page is in a view of `space` pixels if it starts at the half
// `start` of it, with `gap` between the pages.
StripPlace GetStripPlace(int start, bool is_whole, int space, int gap);

// Returns where the page at `index` is in a view of `space` pixels that starts
// at `offset`. A page on its own takes all of it.
StripPlace GetStripPlace(base::span<const StripPage> pages,
                         size_t index,
                         int offset,
                         int space);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_LAYOUT_H_
