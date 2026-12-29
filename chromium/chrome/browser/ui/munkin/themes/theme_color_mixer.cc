// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme_color_mixer.h"

#include "build/build_config.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/color/color_id.h"
#include "ui/color/color_mixer.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/color_recipe.h"
#include "ui/color/color_transform.h"

namespace munkin {

void AddThemeColorMixer(ui::ColorProvider* provider,
                        const ui::ColorProviderKey& key) {
  if (!key.app_background_color || key.app_controller) {
    return;
  }
  const bool dark_mode =
      key.color_mode == ui::ColorProviderKey::ColorMode::kDark;
  const bool high_contrast =
      key.contrast_mode == ui::ColorProviderKey::ContrastMode::kHigh;
  // What is behind changes along the gradient, so this is only for what needs
  // an opaque color. The rest is translucent.
  const SkColor background = *key.app_background_color;
  const SkColor text = GetThemeTextColor(dark_mode);
  const auto on_top = [text](SkAlpha alpha) {
    return ui::ColorTransform(SkColorSetA(text, alpha));
  };
  ui::ColorMixer& mixer = provider->AddMixer();

  mixer[ui::kColorFrameActive] = {background};
  mixer[ui::kColorFrameInactive] = {background};
  for (const ui::ColorId id :
       {kColorToolbar, kColorBookmarkBarBackground, kColorInfoBarBackground}) {
    mixer[id] = {background};
  }

  for (const ui::ColorId id :
       {kColorBookmarkBarForeground, kColorBookmarkButtonIcon,
        kColorBookmarkFolderIcon, kColorFrameCaptionActive,
        kColorFrameCaptionInactive, kColorInfoBarForeground,
        kColorInfoBarButtonIcon, kColorNewTabButtonCRForegroundFrameActive,
        kColorNewTabButtonCRForegroundFrameInactive, kColorOmniboxText,
        kColorTabForegroundActiveFrameActive,
        kColorTabForegroundActiveFrameInactive, kColorToolbarButtonIcon,
        kColorToolbarButtonIconHovered, kColorToolbarButtonIconPressed,
        kColorToolbarButtonText, kColorToolbarText}) {
    mixer[id] = {text};
  }
#if BUILDFLAG(IS_WIN)
  for (const ui::ColorId id :
       {kColorCaptionButtonForegroundActive,
        kColorCaptionButtonForegroundInactive, kColorCaptionButtonOnToolbar}) {
    mixer[id] = {text};
  }
#endif
  const SkAlpha inactive_alpha = high_contrast ? SK_AlphaOPAQUE : 0xD6;
  mixer[kColorTabForegroundInactiveFrameActive] = on_top(inactive_alpha);
  mixer[kColorTabForegroundInactiveFrameInactive] = on_top(inactive_alpha);
  mixer[kColorToolbarButtonIconInactive] = on_top(0x80);
  mixer[kColorToolbarButtonIconDisabled] = on_top(0x61);
  mixer[kColorToolbarTextDisabled] = on_top(0x61);
  mixer[kColorBookmarkBarForegroundDisabled] = on_top(0x61);

  // The address and the tabs.
  const SkAlpha field_alpha = dark_mode ? 0x1F : 0x14;
  mixer[kColorLocationBarBackground] = on_top(field_alpha);
  mixer[kColorLocationBarBackgroundHovered] = on_top(field_alpha + 0x0A);
  for (const ui::ColorId id : {kColorTabBackgroundActiveFrameActive,
                               kColorTabBackgroundActiveFrameInactive,
                               kColorTabBackgroundSelectedFrameActive,
                               kColorTabBackgroundSelectedFrameInactive,
                               kColorTabBackgroundSelectedHoverFrameActive,
                               kColorTabBackgroundSelectedHoverFrameInactive}) {
    mixer[id] = on_top(field_alpha + 0x08);
  }
  for (const ui::ColorId id : {kColorTabBackgroundInactiveFrameActive,
                               kColorTabBackgroundInactiveFrameInactive}) {
    mixer[id] = {SK_ColorTRANSPARENT};
  }
  for (const ui::ColorId id : {kColorTabBackgroundInactiveHoverFrameActive,
                               kColorTabBackgroundInactiveHoverFrameInactive,
                               kColorNewTabButtonInkDropFrameActive,
                               kColorNewTabButtonInkDropFrameInactive,
                               kColorTabStripControlButtonInkDrop,
                               kColorTabStripControlButtonInkDropFrameInactive,
                               kColorToolbarInkDropHover}) {
    mixer[id] = on_top(0x12);
  }
  mixer[kColorToolbarInkDropRipple] = on_top(0x1F);
  mixer[kColorNewTabButtonCRBackgroundFrameActive] = {SK_ColorTRANSPARENT};
  mixer[kColorNewTabButtonCRBackgroundFrameInactive] = {SK_ColorTRANSPARENT};

  const SkAlpha separator_alpha = high_contrast ? SK_AlphaOPAQUE : 0x24;
  for (const ui::ColorId id :
       {kColorBookmarkBarSeparatorChromeRefresh, kColorTabDividerFrameActive,
        kColorTabDividerFrameInactive, kColorToolbarContentAreaSeparator,
        kColorToolbarExtensionSeparatorEnabled, kColorToolbarSeparator,
        kColorToolbarSeparatorDefault}) {
    mixer[id] = on_top(separator_alpha);
  }
  mixer[kColorToolbarContentAreaSeparatorSolid] = ui::GetResultingPaintColor(
      kColorToolbarContentAreaSeparator, kColorToolbar);
}

}  // namespace munkin
