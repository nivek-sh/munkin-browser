// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_WINDOW_THEME_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_WINDOW_THEME_H_

#include <memory>
#include <optional>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "chrome/browser/ui/munkin/themes/steady_animation.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "components/prefs/pref_change_registrar.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "ui/color/color_id.h"
#include "ui/views/animation/animation_delegate_views.h"

class BrowserWindowInterface;

namespace gfx {
class Canvas;
}  // namespace gfx

namespace ui {
struct ColorProviderKey;
}  // namespace ui

namespace views {
class View;
class Widget;
}  // namespace views

namespace munkin {

// The theme of the windows whose space doesn't have its own. It's empty if they
// look like in Helium.
inline constexpr char kThemePref[] = "munkin.theme";

// How long a window takes to go from the theme of a space to another one's.
inline constexpr base::TimeDelta kThemeFadeDuration = base::Milliseconds(260);

// What a window looks like: the theme of the space that it shows, or else the
// general one. The windows that already have a look of their own, like
// incognito ones and apps, don't have it.
class WindowTheme : public views::AnimationDelegateViews {
 public:
  DECLARE_USER_DATA(WindowTheme);

  // `colors_changed` has to work out the colors of `widget` again.
  WindowTheme(BrowserWindowInterface* browser,
              views::Widget* widget,
              base::RepeatingClosure colors_changed);
  WindowTheme(const WindowTheme&) = delete;
  WindowTheme& operator=(const WindowTheme&) = delete;
  ~WindowTheme() override;

  static std::unique_ptr<WindowTheme> MaybeCreate(
      BrowserWindowInterface* browser,
      views::Widget* widget,
      base::RepeatingClosure colors_changed);

  // These accept windows that don't have it.
  static WindowTheme* From(BrowserWindowInterface* browser);
  static const WindowTheme* From(const BrowserWindowInterface* browser);
  static bool HasTheme(const BrowserWindowInterface* browser);

  // Paints on `canvas`, which is the one of `view`, the part of the background
  // of the window that is behind it. Returns false if there is no theme.
  static bool Paint(const BrowserWindowInterface* browser,
                    gfx::Canvas* canvas,
                    const views::View* view);

  // Paints over that, or over `color` if there is no theme, what's left of the
  // theme that the window had.
  static void PaintFade(const BrowserWindowInterface* browser,
                        gfx::Canvas* canvas,
                        const views::View* view,
                        ui::ColorId color);
  static bool IsFading(const BrowserWindowInterface* browser);

  // Fades to it.
  void SetSpaceTheme(const std::optional<Theme>& theme);

  // Shows `theme`, or no theme, until EndPreview(). While `is_dragging`, which
  // changes it all the time, only the background follows: working out the
  // colors is slow, and Chromium keeps every set of them.
  void SetPreview(const std::optional<Theme>& theme, bool is_dragging);
  void EndPreview();
  bool is_previewing() const { return is_previewing_; }

  base::WeakPtr<WindowTheme> GetWeakPtr();

  // Puts the theme in the key that the colors of the window come from.
  void UpdateKey(ui::ColorProviderKey& key) const;

  // views::AnimationDelegateViews:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  // What the window looked like.
  struct Look {
    std::optional<Theme> theme;
    bool dark_mode;
    // For when there is no theme.
    SkColor active_frame;
    SkColor inactive_frame;
    SkColor toolbar;
  };

  Look GetLook() const;
  void StartFade();
  void PaintTheme(gfx::Canvas* canvas,
                  const views::View* view,
                  const Theme& theme,
                  bool dark_mode) const;

  // Returns null if there is none, or if the system decides the colors.
  const Theme* GetTheme() const;
  void OnGeneralThemeChanged();
  void OnChanged();

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<views::Widget> widget_;
  const base::RepeatingClosure colors_changed_;
  std::optional<Theme> general_theme_;
  std::optional<Theme> space_theme_;
  bool is_previewing_ = false;
  std::optional<Theme> preview_;
  // The one that the colors still come from.
  std::optional<Theme> drag_start_;
  // There's one while it fades.
  std::optional<Look> old_look_;
  SteadyAnimation fade_;
  PrefChangeRegistrar prefs_;
  ui::ScopedUnownedUserData<WindowTheme> scoped_unowned_user_data_;
  base::WeakPtrFactory<WindowTheme> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_WINDOW_THEME_H_
