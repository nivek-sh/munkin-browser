// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_BROWSER_ACTIONS_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_BROWSER_ACTIONS_H_

#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "chrome/browser/ui/munkin/ai/prompt.h"
#include "components/tabs/public/tab_interface.h"

class BrowserWindowInterface;
class GURL;

namespace base {
class DictValue;
}  // namespace base

namespace munkin {

// Whether the page at `url` can be shared. The browser's own can't.
bool CanSharePage(const GURL& url);
// The same for the page in `tab`, which can also be in the hands of an agent.
bool CanShareTab(tabs::TabInterface* tab);

// Returns the tabs of the space that `browser` shows whose pages can be shared.
std::vector<tabs::TabInterface*> GetTabsToShare(
    BrowserWindowInterface* browser);

// Reads the text of the page in `tab`. It doesn't wait for long.
void ReadPage(tabs::TabInterface* tab,
              base::OnceCallback<void(SharedPage)> callback);

// Returns the text that is selected in the page in `tab`.
std::string GetSelection(tabs::TabInterface* tab);

// Returns what `action` does, to show it, with what the browser knows about the
// tabs and not with what the AI says. `spaces` has their ids.
base::DictValue DescribeAction(BrowserWindowInterface* browser,
                               const ProposedAction& action,
                               const std::vector<std::string>& spaces);

// Does `action` with the tabs that are still in `browser`.
void RunAction(BrowserWindowInterface* browser,
               const ProposedAction& action,
               const std::vector<std::string>& spaces);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_BROWSER_ACTIONS_H_
