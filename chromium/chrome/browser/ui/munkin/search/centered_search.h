// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_CENTERED_SEARCH_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_CENTERED_SEARCH_H_

class BrowserWindowInterface;

namespace munkin {

// Whether to search in the center of the page. Otherwise the address bar and
// the new tabs work as in Helium.
inline constexpr char kCenteredSearchPref[] = "munkin.search.centered";

// The last way of searching with a picture, that is the first one the next
// time.
inline constexpr char kPictureMethodPref[] = "munkin.search.picture_method";

// Where what is chosen opens.
enum class SearchTarget {
  // The search has the address of the page.
  kCurrentTab,
  // There is no new tab until something is chosen.
  kNewTab,
};

// Shows the search in the center of the page of `browser`. If the user asks for
// it again it closes, but pages like the new tab one only ask for it to be
// there. From a popup, the search for a new tab shows in the last window with
// tabs, that comes to the front. Returns false if the window doesn't have it,
// and then the caller has to do what it does in Helium.
bool ShowCenteredSearch(BrowserWindowInterface* browser,
                        SearchTarget target,
                        bool is_user_initiated = true);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_CENTERED_SEARCH_H_
