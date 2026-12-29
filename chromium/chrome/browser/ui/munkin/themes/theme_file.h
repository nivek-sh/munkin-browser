// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_FILE_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_FILE_H_

#include <optional>
#include <string>
#include <string_view>

#include "chrome/browser/ui/munkin/themes/theme.h"

namespace base {
class FilePath;
}  // namespace base

namespace munkin {

// A theme in a file of its own, to give it to someone or keep it.
std::string ThemeToJson(const Theme& theme);
// Returns nothing if `json` isn't a theme.
std::optional<Theme> ThemeFromJson(std::string_view json);

// These block.
bool WriteTheme(const base::FilePath& path, const Theme& theme);
std::optional<Theme> ReadTheme(const base::FilePath& path);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_FILE_H_
