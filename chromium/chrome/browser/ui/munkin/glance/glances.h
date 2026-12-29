// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_GLANCE_GLANCES_H_
#define CHROME_BROWSER_UI_MUNKIN_GLANCE_GLANCES_H_

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "components/tabs/public/tab_interface.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class GURL;
class TabStripModel;
struct NavigateParams;

namespace content {
struct OpenURLParams;
class WebContents;
}  // namespace content

namespace sessions {
struct SessionWindow;
}  // namespace sessions

namespace munkin {

// What Chromium's code needs from the glances of a window. A glance is a tab
// that floats over the page of another one, its base. The tab strip doesn't
// list it, and shows the base as the active tab instead. Each tab has one at
// most. Popups and apps don't have glances.
class Glances {
 public:
  DECLARE_USER_DATA(Glances);

  using SessionData = std::map<std::string, std::string>;

  virtual ~Glances() = default;

  // Returns the base of `tab`, or null if it isn't a glance.
  static tabs::TabInterface* GetBase(const tabs::TabInterface* tab);
  // Returns the glance over `tab`, or null if it has none.
  static tabs::TabInterface* GetGlance(const tabs::TabInterface* tab);

  // Returns what the tab strip lists for `tab`, which is its base if it's a
  // glance.
  static tabs::TabInterface* GetListedTab(tabs::TabInterface* tab);
  static int GetListedIndex(const TabStripModel* model, int index);

  // Adds to `tabs` the ones that change when the glances among them do.
  static void AddListedTabs(std::set<tabs::TabInterface*>& tabs);

  // Returns what to show when `tab` is activated, which is its glance if it has
  // one. A tab that's pressed could be about to be dragged, so its glance waits
  // until it's released.
  static tabs::TabInterface* GetTabToActivate(tabs::TabInterface* tab,
                                              bool is_pressed);

  // Returns whether the link to `url` in the page of `source` can open in a
  // glance.
  static bool CanOpen(content::WebContents* source, const GURL& url);
  // Opens it, instead of where `params` says.
  static void Open(content::WebContents* source, content::OpenURLParams params);

  // Opens the window that the page in `params.source_contents` asks for in the
  // same glance, if it's in one and it's for a link. Returns whether Chromium
  // must not create it, which is only for windows that the page can't talk to.
  // `params` can't tell when it's for a form, which would lose what it sends.
  static bool OpenInPlace(NavigateParams params);

  // Returns the base of the tab that `params` is about to open in `browser`, or
  // null if it doesn't go in a glance.
  static tabs::TabHandle Claim(BrowserWindowInterface* browser,
                               NavigateParams* params);
  // Makes `tab` the glance of `base`, before inserting it.
  static void Add(BrowserWindowInterface* browser,
                  tabs::TabHandle tab,
                  tabs::TabHandle base);

  // Closes the glances of `tabs`, which the user is closing. Returns whether
  // they're only glances.
  static bool HandleUserClosingTabs(BrowserWindowInterface* browser,
                                    const std::vector<tabs::TabHandle>& tabs);

  // Remembers the link that the mouse is over in `contents`.
  static void SetHoveredLink(content::WebContents* contents, const GURL& url);

  // Returns what the session has to remember about the tab with `contents`.
  static SessionData GetSessionData(content::WebContents* contents);
  // Takes the glances out of the windows that are going to be restored.
  static void DropFromSession(
      std::vector<std::unique_ptr<sessions::SessionWindow>>& windows);

 protected:
  // The key of what the session remembers, which is the ID of the base.
  static constexpr char kSessionKey[] = "munkin.glance";

  virtual tabs::TabHandle FindBase(tabs::TabHandle tab) const = 0;
  virtual tabs::TabHandle FindGlance(tabs::TabHandle tab) const = 0;
  virtual bool IsKeepingBase() const = 0;
  virtual bool IsEnabled() const = 0;
  virtual void OpenFrom(tabs::TabInterface* tab,
                        content::OpenURLParams params) = 0;
  virtual tabs::TabHandle ClaimNewTab(NavigateParams* params) = 0;
  virtual void AddGlance(tabs::TabHandle tab, tabs::TabHandle base) = 0;
  virtual void CloseGlanceOf(tabs::TabInterface* base) = 0;
  virtual void OnLinkHovered(content::WebContents* contents,
                             const GURL& url) = 0;
  // Returns the last link that the mouse was over, if it's in `contents`.
  virtual GURL GetHoveredLink(content::WebContents* contents) const = 0;

 private:
  static Glances* From(const tabs::TabInterface* tab);
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_GLANCE_GLANCES_H_
