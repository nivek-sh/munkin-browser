// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_SPACE_TABS_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_SPACE_TABS_H_

#include <memory>
#include <string>

class GURL;
class Profile;

namespace content {
class WebContents;
}  // namespace content

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

// These open a tab for the person in the space with the id `space`, in the last
// window that they have used, or in a new one if there's none. They show it.
void OpenTabInSpace(Profile* profile,
                    const std::string& space,
                    const GURL& url);
void AddTabInSpace(Profile* profile,
                   const std::string& space,
                   std::unique_ptr<content::WebContents> contents);

// Shows `tab`, with its window in front.
void ActivateTab(tabs::TabInterface* tab);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_SPACE_TABS_H_
