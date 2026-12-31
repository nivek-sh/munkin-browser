// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/widget_theme.h"

#include <optional>

#include "chrome/browser/themes/theme_service.h"
#include "ui/color/color_provider_key.h"
#include "ui/views/widget/widget.h"

namespace munkin {

void UseThemeOf(const ThemeService& service, views::Widget& widget) {
  std::optional<ui::ColorProviderKey::ColorMode> mode;
  switch (service.GetBrowserColorScheme()) {
    case ThemeService::BrowserColorScheme::kSystem:
      break;
    case ThemeService::BrowserColorScheme::kLight:
      mode = ui::ColorProviderKey::ColorMode::kLight;
      break;
    case ThemeService::BrowserColorScheme::kDark:
      mode = ui::ColorProviderKey::ColorMode::kDark;
      break;
  }
  widget.SetColorModeOverride(mode);
}

}  // namespace munkin
