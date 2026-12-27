// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/punku/themes/window_theme.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/types/optional_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/punku/themes/theme_painter.h"
#include "components/prefs/pref_service.h"
#include "ui/color/color_provider_key.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace punku {

namespace {

// Less than this and the accent color is gray, like the theme.
constexpr double kMinSaturation = 0.08;

void SchedulePaintOfAll(views::View* view) {
  view->SchedulePaint();
  for (views::View* child : view->children()) {
    SchedulePaintOfAll(child);
  }
}

}  // namespace

DEFINE_USER_DATA(WindowTheme);

WindowTheme::WindowTheme(BrowserWindowInterface* browser,
                         views::Widget* widget,
                         base::RepeatingClosure colors_changed)
    : browser_(*browser),
      widget_(*widget),
      colors_changed_(std::move(colors_changed)),
      scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {
  PrefService* const prefs = browser->GetProfile()->GetPrefs();
  general_theme_ = Theme::FromValue(prefs->GetDict(kThemePref));
  prefs_.Init(prefs);
  prefs_.Add(kThemePref,
             base::BindRepeating(&WindowTheme::OnGeneralThemeChanged,
                                 base::Unretained(this)));
}

WindowTheme::~WindowTheme() = default;

// static
std::unique_ptr<WindowTheme> WindowTheme::MaybeCreate(
    BrowserWindowInterface* browser,
    views::Widget* widget,
    base::RepeatingClosure colors_changed) {
  const BrowserWindowInterface::Type type = browser->GetType();
  if ((type != BrowserWindowInterface::Type::TYPE_NORMAL &&
       type != BrowserWindowInterface::Type::TYPE_POPUP) ||
      browser->GetProfile()->IsOffTheRecord()) {
    return nullptr;
  }
  return std::make_unique<WindowTheme>(browser, widget,
                                       std::move(colors_changed));
}

// static
WindowTheme* WindowTheme::From(BrowserWindowInterface* browser) {
  return Get(browser->GetUnownedUserDataHost());
}

// static
const WindowTheme* WindowTheme::From(const BrowserWindowInterface* browser) {
  return Get(browser->GetUnownedUserDataHost());
}

// static
bool WindowTheme::HasTheme(const BrowserWindowInterface* browser) {
  const WindowTheme* const window = From(browser);
  return window && window->GetTheme();
}

// static
bool WindowTheme::Paint(const BrowserWindowInterface* browser,
                        gfx::Canvas* canvas,
                        const views::View* view) {
  const WindowTheme* const window = From(browser);
  const Theme* const theme = window ? window->GetTheme() : nullptr;
  if (!theme) {
    return false;
  }

  const views::View* const root = window->widget_->GetRootView();
  gfx::RectF bounds(root->GetLocalBounds());
  if (view->GetWidget() == &window->widget_.get()) {
    bounds = views::View::ConvertRectToTarget(root, view, bounds);
  }

  const bool dark_mode =
      window->widget_->GetColorMode() == ui::ColorProviderKey::ColorMode::kDark;
  PaintTheme(canvas, *theme, dark_mode, bounds);
  return true;
}

void WindowTheme::SetSpaceTheme(const std::optional<Theme>& theme) {
  if (space_theme_ != theme) {
    space_theme_ = theme;
    OnChanged();
  }
}

void WindowTheme::SetPreview(const std::optional<Theme>& theme,
                             bool is_dragging) {
  if (is_dragging && !drag_start_) {
    if (const Theme* const old_theme = GetTheme()) {
      drag_start_ = *old_theme;
    }
  }
  is_previewing_ = true;
  preview_ = theme;
  if (is_dragging && drag_start_) {
    SchedulePaintOfAll(widget_->GetRootView());
    return;
  }
  drag_start_.reset();
  OnChanged();
}

void WindowTheme::EndPreview() {
  if (is_previewing_) {
    is_previewing_ = false;
    preview_.reset();
    drag_start_.reset();
    OnChanged();
  }
}

base::WeakPtr<WindowTheme> WindowTheme::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void WindowTheme::UpdateKey(ui::ColorProviderKey& key) const {
  const Theme* const theme = drag_start_ ? &*drag_start_ : GetTheme();
  if (!theme) {
    return;
  }
  if (theme->mode != Theme::Mode::kAuto) {
    key.color_mode = theme->mode == Theme::Mode::kDark
                         ? ui::ColorProviderKey::ColorMode::kDark
                         : ui::ColorProviderKey::ColorMode::kLight;
  }
  const SkColor accent = theme->colors.front();
  color_utils::HSL hsl;
  color_utils::SkColorToHSL(accent, &hsl);
  key.user_color = accent;
  key.user_color_source =
      hsl.s < kMinSaturation ? ui::ColorProviderKey::UserColorSource::kGrayscale
                             : ui::ColorProviderKey::UserColorSource::kAccent;
  key.scheme_variant = std::nullopt;
  key.custom_theme = nullptr;
  key.frame_style = ui::ColorProviderKey::FrameStyle::kDefault;
  // Only apps have it otherwise. It's how AddThemeColorMixer() knows that there
  // is a theme, without adding anything to the key.
  key.app_background_color = GetAverageColor(GetThemeBackgroundColors(
      *theme, key.color_mode == ui::ColorProviderKey::ColorMode::kDark));
}

const Theme* WindowTheme::GetTheme() const {
  if (widget_->GetNativeTheme()->forced_colors() !=
      ui::ColorProviderKey::ForcedColors::kNone) {
    return nullptr;
  }
  if (is_previewing_) {
    return base::OptionalToPtr(preview_);
  }
  if (space_theme_) {
    return &*space_theme_;
  }
  return base::OptionalToPtr(general_theme_);
}

void WindowTheme::OnGeneralThemeChanged() {
  std::optional<Theme> theme =
      Theme::FromValue(browser_->GetProfile()->GetPrefs()->GetDict(kThemePref));
  if (general_theme_ != theme) {
    general_theme_ = std::move(theme);
    if (!space_theme_) {
      OnChanged();
    }
  }
}

void WindowTheme::OnChanged() {
  colors_changed_.Run();
  // Two themes can have the same colors and still look different.
  if (views::View* const root = widget_->GetRootView()) {
    SchedulePaintOfAll(root);
  }
}

}  // namespace punku
