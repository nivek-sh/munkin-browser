// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/window_theme.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "base/types/optional_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/themes/theme_painter.h"
#include "components/prefs/pref_service.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace munkin {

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
    : views::AnimationDelegateViews(widget->GetRootView()),
      browser_(*browser),
      widget_(*widget),
      colors_changed_(std::move(colors_changed)),
      fade_(kThemeFadeDuration, this),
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

  window->PaintTheme(canvas, view, *theme,
                     window->widget_->GetColorMode() ==
                         ui::ColorProviderKey::ColorMode::kDark);
  return true;
}

// static
void WindowTheme::PaintFade(const BrowserWindowInterface* browser,
                            gfx::Canvas* canvas,
                            const views::View* view,
                            ui::ColorId color) {
  if (!IsFading(browser)) {
    return;
  }
  const WindowTheme* const window = From(browser);
  const Look& look = *window->old_look_;
  const U8CPU alpha = gfx::Tween::IntValueBetween(
      gfx::Tween::CalculateValue(
          gfx::Tween::EASE_IN_OUT,
          window->fade_.is_animating() ? window->fade_.GetCurrentValue() : 0),
      0xFF, 0);
  if (look.theme) {
    canvas->SaveLayerAlpha(alpha);
    window->PaintTheme(canvas, view, *look.theme, look.dark_mode);
    canvas->Restore();
    return;
  }
  const SkColor old_color = color == kColorToolbar ? look.toolbar
                            : color == ui::kColorFrameInactive
                                ? look.inactive_frame
                                : look.active_frame;
  canvas->DrawColor(SkColorSetA(old_color, alpha));
}

// static
bool WindowTheme::IsFading(const BrowserWindowInterface* browser) {
  const WindowTheme* const window = From(browser);
  return window && window->old_look_;
}

void WindowTheme::SetSpaceTheme(const std::optional<Theme>& theme) {
  if (space_theme_ == theme) {
    return;
  }
  // A fade that hasn't started still does it from the same place.
  if (!old_look_ || fade_.is_animating()) {
    old_look_.reset();
    if (!is_previewing_ && widget_->IsVisible() &&
        SteadyAnimation::IsWanted()) {
      old_look_ = GetLook();
    }
  }
  space_theme_ = theme;
  if (old_look_ && old_look_->theme == base::OptionalFromPtr(GetTheme())) {
    old_look_.reset();
  }
  fade_.Stop();
  if (old_look_) {
    // Once the tabs of the space are there, which is also when they slide.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&WindowTheme::StartFade, weak_factory_.GetWeakPtr()));
  }
  OnChanged();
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

void WindowTheme::StartFade() {
  if (old_look_) {
    fade_.Start();
  }
}

void WindowTheme::AnimationProgressed(const gfx::Animation* animation) {
  SchedulePaintOfAll(widget_->GetRootView());
}

void WindowTheme::AnimationEnded(const gfx::Animation* animation) {
  old_look_.reset();
  if (views::View* const root = widget_->GetRootView()) {
    SchedulePaintOfAll(root);
  }
}

WindowTheme::Look WindowTheme::GetLook() const {
  const ui::ColorProvider* const colors = widget_->GetColorProvider();
  return {.theme = base::OptionalFromPtr(GetTheme()),
          .dark_mode =
              widget_->GetColorMode() == ui::ColorProviderKey::ColorMode::kDark,
          .active_frame = colors->GetColor(ui::kColorFrameActive),
          .inactive_frame = colors->GetColor(ui::kColorFrameInactive),
          .toolbar = colors->GetColor(kColorToolbar)};
}

void WindowTheme::PaintTheme(gfx::Canvas* canvas,
                             const views::View* view,
                             const Theme& theme,
                             bool dark_mode) const {
  const views::View* const root = widget_->GetRootView();
  gfx::RectF bounds(root->GetLocalBounds());
  if (view->GetWidget() == &widget_.get()) {
    bounds = views::View::ConvertRectToTarget(root, view, bounds);
  }
  munkin::PaintTheme(canvas, theme, dark_mode, bounds);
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

}  // namespace munkin
