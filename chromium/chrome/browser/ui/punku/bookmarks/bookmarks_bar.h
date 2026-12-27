// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_BOOKMARKS_BOOKMARKS_BAR_H_
#define CHROME_BROWSER_UI_PUNKU_BOOKMARKS_BOOKMARKS_BAR_H_

class Profile;

namespace punku {

// Whether everything that the bookmarks bar could show is in the column, so
// that the bar would only take up space.
bool IsBookmarksBarLeftEmpty(Profile* profile);

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_BOOKMARKS_BOOKMARKS_BAR_H_
