// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_LINKS_OUTSIDE_LINKS_H_
#define CHROME_BROWSER_UI_PUNKU_LINKS_OUTSIDE_LINKS_H_

#include "chrome/browser/ui/startup/startup_tab.h"

class BrowserWindowInterface;
class Profile;

namespace base {
class CommandLine;
}  // namespace base

namespace punku {

// Whether to ask for the space of the links that other programs open, if their
// site doesn't have one. Otherwise they open in the one that's shown.
inline constexpr char kAskForSpacePref[] = "punku.spaces.ask_for_links";

// Takes out of `tabs`, which another program has asked to open with
// `command_line`, the links that someone has to choose a space for, and asks
// for it in `browser`, or in the next window that opens if it's null. Returns
// whether it has taken all of them.
bool AskForSpace(Profile* profile,
                 const base::CommandLine& command_line,
                 BrowserWindowInterface* browser,
                 StartupTabs* tabs);

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_LINKS_OUTSIDE_LINKS_H_
