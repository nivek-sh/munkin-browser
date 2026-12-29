// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme_slider.h"

#include "base/functional/bind.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"

namespace munkin {

ThemeSlider::ThemeSlider(views::SliderListener* listener)
    : views::Slider(listener) {
  // Slider doesn't paint again by itself.
  enabled_subscription_ = AddEnabledChangedCallback(
      base::BindRepeating(&ThemeSlider::SchedulePaint, base::Unretained(this)));
}

ThemeSlider::~ThemeSlider() = default;

SkColor ThemeSlider::GetThumbColor() const {
  return GetEnabled() ? GetColorProvider()->GetColor(ui::kColorSliderThumb)
                      : GetTroughColor();
}

SkColor ThemeSlider::GetTroughColor() const {
  return SkColorSetA(GetColorProvider()->GetColor(ui::kColorLabelForeground),
                     GetEnabled() ? 0x50 : 0x28);
}

BEGIN_METADATA(ThemeSlider)
END_METADATA

}  // namespace munkin
