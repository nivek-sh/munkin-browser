// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_THEMES_WINDOW_THEME_H_
#define CHROME_BROWSER_UI_PUNKU_THEMES_WINDOW_THEME_H_

#include <memory>
#include <optional>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "chrome/browser/ui/punku/themes/theme.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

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

namespace punku {

// The theme of the windows whose space doesn't have its own. It's empty if they
// look like in Helium.
inline constexpr char kThemePref[] = "punku.theme";

// What a window looks like: the theme of the space that it shows, or else the
// general one. The windows that already have a look of their own, like
// incognito ones and apps, don't have it.
class WindowTheme {
 public:
  DECLARE_USER_DATA(WindowTheme);

  // `colors_changed` has to work out the colors of `widget` again.
  WindowTheme(BrowserWindowInterface* browser,
              views::Widget* widget,
              base::RepeatingClosure colors_changed);
  WindowTheme(const WindowTheme&) = delete;
  WindowTheme& operator=(const WindowTheme&) = delete;
  ~WindowTheme();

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

  void SetSpaceTheme(const std::optional<Theme>& theme);

  // Puts the theme in the key that the colors of the window come from.
  void UpdateKey(ui::ColorProviderKey& key) const;

 private:
  // Returns null if there is none, or if the system decides the colors.
  const Theme* GetTheme() const;
  void OnGeneralThemeChanged();
  void OnChanged();

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<views::Widget> widget_;
  const base::RepeatingClosure colors_changed_;
  std::optional<Theme> general_theme_;
  std::optional<Theme> space_theme_;
  PrefChangeRegistrar prefs_;
  ui::ScopedUnownedUserData<WindowTheme> scoped_unowned_user_data_;
};

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_THEMES_WINDOW_THEME_H_
