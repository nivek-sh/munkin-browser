// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "ui/views/layout/munkin_corners.h"

#include <algorithm>

#include "ui/gfx/geometry/size.h"

namespace munkin {

namespace {

// Only the UI thread uses it.
Corners g_corners = Corners::kSoft;

}  // namespace

void SetCorners(Corners corners) {
  g_corners = corners;
}

int GetCornerRadius(int soft_radius) {
  switch (g_corners) {
    case Corners::kSoft:
      return soft_radius;
    case Corners::kStraight:
      return 0;
    case Corners::kRound:
      // The tabs and the buttons, which are around 30 px high, almost get to
      // be pills.
      return soft_radius * 7 / 4;
  }
}

int GetFullCornerRadius(const gfx::Size& size) {
  return g_corners == Corners::kStraight
             ? 0
             : std::min(size.width(), size.height()) / 2;
}

int GetMenuCornerRadius(int soft_radius) {
  return std::max(1, GetCornerRadius(soft_radius));
}

}  // namespace munkin
