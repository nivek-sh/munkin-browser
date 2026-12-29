// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_SWATCHES_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_SWATCHES_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

namespace munkin {

class ThemeSwatch;

// The themes that come with the browser, and having none, to choose one.
class ThemeSwatches : public views::View {
  METADATA_HEADER(ThemeSwatches, views::View)

 public:
  using ChosenCallback =
      base::RepeatingCallback<void(const std::optional<Theme>&)>;

  explicit ThemeSwatches(ChosenCallback callback);
  ~ThemeSwatches() override;

  // Marks the one that is like `theme`, if any.
  void SetSelected(const std::optional<Theme>& theme);

  // What having no theme means.
  void SetNoneName(const std::u16string& name);

  // views::View:
  views::View* GetSelectedViewForGroup(int group) override;

 private:
  std::vector<raw_ptr<ThemeSwatch>> swatches_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_SWATCHES_H_
