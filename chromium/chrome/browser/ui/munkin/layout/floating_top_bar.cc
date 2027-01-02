// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/layout/floating_top_bar.h"

#include <memory>

#include "ui/base/class_property.h"
#include "ui/compositor/layer.h"
#include "ui/decoration/decoration.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/views/view.h"
#include "ui/views/view_decoration.h"

DEFINE_UI_CLASS_PROPERTY_TYPE(views::ViewDecoration*)

namespace munkin {

namespace {

constexpr int kElevation = 8;

// Only a bar that floats has one.
DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(views::ViewDecoration, kShadowKey)

}  // namespace

bool SetTopBarFloating(views::View* bar,
                       views::View* tabs,
                       views::View* above,
                       size_t docked_index,
                       bool is_floating) {
  views::View* const window = bar->parent();
  // The pages are layers, so what's over them has to be one too.
  if (tabs->parent() == window && is_floating != !!tabs->layer()) {
    if (is_floating) {
      tabs->SetPaintToLayer();
      tabs->layer()->SetFillsBoundsOpaquely(false);
    } else {
      tabs->DestroyLayer();
    }
  }

  if (is_floating == !!bar->GetProperty(kShadowKey)) {
    return false;
  }
  if (is_floating) {
    auto shadow = std::make_unique<views::ViewDecoration>(bar);
    shadow->SetRoundedCorners(gfx::RoundedCornersF());
    shadow->SetShadow(kElevation);
    bar->layer()->SetFillsBoundsOpaquely(false);
    bar->SetProperty(kShadowKey, std::move(shadow));
    // It leaves its place, which is before.
    window->ReorderChildView(bar, *window->GetIndexOf(above) - 1);
  } else {
    bar->ClearProperty(kShadowKey);
    bar->DestroyLayer();
    window->ReorderChildView(bar, docked_index);
  }
  return true;
}

void SetTopBarShadowOpacity(views::View* bar, float opacity) {
  if (views::ViewDecoration* const shadow = bar->GetProperty(kShadowKey)) {
    shadow->decoration()->layer()->SetOpacity(opacity);
  }
}

}  // namespace munkin
