// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_ARCHIVE_ARCHIVE_PREFS_H_
#define CHROME_BROWSER_UI_PUNKU_ARCHIVE_ARCHIVE_PREFS_H_

namespace punku {

// How many days a tab can go unused before it's archived, or 0 to leave them
// all where they are.
inline constexpr char kArchiveAfterPref[] = "punku.archive.after_days";

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_ARCHIVE_ARCHIVE_PREFS_H_
