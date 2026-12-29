// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef UI_VIEWS_LAYOUT_MUNKIN_CORNERS_H_
#define UI_VIEWS_LAYOUT_MUNKIN_CORNERS_H_

#include "ui/views/views_export.h"

namespace gfx {
class Size;
}  // namespace gfx

namespace munkin {

// The shape of the corners of the whole interface. The numbers are saved in
// the preferences.
enum class Corners {
  // As they were designed.
  kSoft = 0,
  kStraight = 1,
  kRound = 2,
  kMaxValue = kRound,
};

VIEWS_EXPORT void SetCorners(Corners corners);

// Returns the radius for a corner that has `soft_radius` by design.
VIEWS_EXPORT int GetCornerRadius(int soft_radius);

// The same for something that by design ends in half circles.
VIEWS_EXPORT int GetFullCornerRadius(const gfx::Size& size);

// The same for a menu. It's never 0, because menus without rounded corners have
// another border, without a shadow.
VIEWS_EXPORT int GetMenuCornerRadius(int soft_radius);

}  // namespace munkin

#endif  // UI_VIEWS_LAYOUT_MUNKIN_CORNERS_H_
