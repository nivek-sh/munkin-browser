// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_GLANCE_GLANCE_PREFS_H_
#define CHROME_BROWSER_UI_PUNKU_GLANCE_GLANCE_PREFS_H_

namespace punku {

// Whether the links can be opened in a glance, with Alt+click or their menu.
inline constexpr char kGlancePref[] = "punku.glance.enabled";

// Whether the links of the pinned tabs that go to another site do it alone.
inline constexpr char kGlanceForPinsPref[] = "punku.glance.pins";

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_GLANCE_GLANCE_PREFS_H_
