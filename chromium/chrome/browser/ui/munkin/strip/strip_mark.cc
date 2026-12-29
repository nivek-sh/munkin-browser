// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/strip_mark.h"

#include <algorithm>

#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/strip/strips.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/view.h"

namespace munkin {

namespace {

constexpr int kThickness = 3;
constexpr int kLength = 16;
constexpr int kMargin = 2;

}  // namespace

void PaintStripMark(gfx::Canvas* canvas,
                    const views::View& view,
                    const tabs::TabInterface* tab,
                    bool is_vertical) {
  if (!tab || !view.GetColorProvider() || !Strips::IsInView(tab)) {
    return;
  }
  gfx::Rect line = view.GetLocalBounds();
  line.ClampToCenteredSize(is_vertical ? gfx::Size(kThickness, kLength)
                                       : gfx::Size(kLength, kThickness));
  if (is_vertical) {
    line.set_x(view.GetMirroredXWithWidthInView(kMargin, kThickness));
  } else {
    line.set_y(view.height() - kMargin - kThickness);
  }
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(view.GetColorProvider()->GetColor(
      kColorMultiContentsViewActiveContentOutline));
  canvas->DrawRoundRect(gfx::RectF(line), kThickness / 2.0f, flags);
}

}  // namespace munkin
