// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_THEMES_INCLUDED_THEMES_H_
#define CHROME_BROWSER_UI_PUNKU_THEMES_INCLUDED_THEMES_H_

#include "base/containers/span.h"
#include "chrome/browser/ui/punku/themes/theme.h"

namespace punku {

// A theme that comes with the browser.
struct IncludedTheme {
  // The id of its text.
  int name;
  Theme theme;
};

base::span<const IncludedTheme> GetIncludedThemes();

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_THEMES_INCLUDED_THEMES_H_
