// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_SLIDER_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_SLIDER_H_

#include "base/callback_list.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/slider.h"

namespace munkin {

// Chromium's is hard to see on a bubble, and looks the same when disabled.
class ThemeSlider : public views::Slider {
  METADATA_HEADER(ThemeSlider, views::Slider)

 public:
  explicit ThemeSlider(views::SliderListener* listener);
  ~ThemeSlider() override;

 private:
  // views::Slider:
  SkColor GetThumbColor() const override;
  SkColor GetTroughColor() const override;

  base::CallbackListSubscription enabled_subscription_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_SLIDER_H_
