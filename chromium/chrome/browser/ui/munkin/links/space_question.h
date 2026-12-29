// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_LINKS_SPACE_QUESTION_H_
#define CHROME_BROWSER_UI_MUNKIN_LINKS_SPACE_QUESTION_H_

#include "chrome/browser/ui/startup/startup_tab.h"

class BrowserWindowInterface;

namespace munkin {

// Asks in the center of the page of `browser`, that comes to the front, in
// which space to open `links`, and opens them there. Closing the question
// doesn't open them. If it's already asking, they're added to the other ones.
void ShowSpaceQuestion(StartupTabs links, BrowserWindowInterface* browser);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_LINKS_SPACE_QUESTION_H_
