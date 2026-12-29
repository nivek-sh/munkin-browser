// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_TAB_SPACES_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_TAB_SPACES_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_helpers.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class GURL;
class TabStripModel;
struct NavigateParams;

namespace base {
class Value;
}  // namespace base

namespace content {
class StoragePartitionConfig;
class WebContents;
}  // namespace content

namespace ui {
class SimpleMenuModel;
}  // namespace ui

namespace munkin {

// What Chromium's code needs from the spaces of a window. Windows without
// spaces, like incognito ones, popups and apps, don't have it.
class TabSpaces {
 public:
  DECLARE_USER_DATA(TabSpaces);

  // The keys of the extra data of the session, by tab: its space, and whether
  // it's only pinned there, which isn't empty if it is.
  static constexpr char kSpaceKey[] = "munkin.space";
  static constexpr char kPinnedInSpaceKey[] = "munkin.pinned_in_space";
  using SessionData = std::map<std::string, std::string>;

  virtual ~TabSpaces() = default;

  // Returns whether the tab strip doesn't list `tab`, because it's in a space
  // other than the one its window shows or because it's a glance.
  static bool IsTabHidden(const tabs::TabInterface* tab);

  // Returns the id of the space of `tab`, which can be null. It's an empty
  // string if there are no spaces or if it's pinned in all of them.
  static std::string GetSpace(const tabs::TabInterface* tab);

  // Returns the first index from `index`, going forward or backward by `step`,
  // that isn't the one of a hidden tab. It can be past the ends of `model`.
  static int SkipHiddenTabs(const TabStripModel* model, int index, int step);

  // Runs a command from space_commands.h. Does nothing in a window without
  // spaces.
  static void RunCommand(BrowserWindowInterface* browser, int command_id);

  // Returns the menu to move `tabs` to another space, or null if they can't.
  static std::unique_ptr<ui::SimpleMenuModel> CreateMoveMenu(
      const std::vector<tabs::TabHandle>& tabs);

  // Returns the text of the menu item that pins `tabs` only in their space, or
  // in every space if they already are. There's no value if it isn't shown.
  static std::optional<int> GetPinInSpaceLabel(
      const std::vector<tabs::TabHandle>& tabs);

  // Runs that item. Returns whether there are tabs that still have to be
  // pinned, which are only pinned in their space once they are.
  static bool TogglePinnedInSpace(const std::vector<tabs::TabHandle>& tabs);

  // Returns where a new tab of the space that `browser` shows has to open, if
  // the space decides it.
  static std::optional<content::StoragePartitionConfig> GetNewTabPartition(
      BrowserWindowInterface* browser);

  // Returns whether the page at `url` always opens in the same space, if
  // `browser` has spaces.
  static bool HasSpaceForPage(BrowserWindowInterface* browser, const GURL& url);

  // Returns whether going to `url` from the active tab, which is a new one, has
  // to open another one, because its page always opens in another space.
  static bool LeavesNewTab(BrowserWindowInterface* browser, const GURL& url);

  // Sends the new tab that `params` is about to open in `browser` to the space
  // of its page, if it always opens in the same one. The caller has to keep the
  // result until the tab has been inserted.
  [[nodiscard]] static base::ScopedClosureRunner RouteNewTab(
      BrowserWindowInterface* browser,
      NavigateParams* params);

  // Opens the window that the page in `params.source_contents` asks for, if it
  // has to be in a space with another container. The one that Chromium creates
  // can't change it. Returns whether Chromium must not create it, which is
  // only for windows that the page can't talk to.
  static bool OpenInOtherContainer(NavigateParams params);

  // Returns the menu to choose the space where the page of `tabs` always opens,
  // or null if they aren't of the same site.
  static std::unique_ptr<ui::SimpleMenuModel> CreateSiteMenu(
      const std::vector<tabs::TabHandle>& tabs);
  // Returns the text of the item that opens it.
  static std::u16string GetSiteMenuLabel(
      const std::vector<tabs::TabHandle>& tabs);

  // Shows the tab whose handle is `tab`, if it's still in `browser`.
  static void ShowTab(BrowserWindowInterface* browser, const base::Value& tab);

  // Returns what the session has to remember about the tab with `contents`.
  static SessionData GetSessionData(content::WebContents* contents);

  // Holds what the session remembered until the restored tab is in a window,
  // and gives it back, which can only be done once. It's empty for other tabs.
  static void StashSessionData(content::WebContents* contents,
                               const SessionData& extra_data);
  static SessionData TakeSessionData(content::WebContents* contents);

  // Gives `group`, which `browser` has just reopened, the space, the icon and
  // the level that the session remembered for one of its tabs. Saved groups
  // reopen from a copy that doesn't know about them.
  static void RestoreGroup(BrowserWindowInterface* browser,
                           const std::optional<tab_groups::TabGroupId>& group,
                           const SessionData& extra_data);

 protected:
  virtual void MoveTabsTo(const std::string& space,
                          const std::vector<tabs::TabHandle>& tabs) = 0;
  virtual bool IsHidden(const tabs::TabInterface* tab) const = 0;
  virtual void Run(int command_id) = 0;
  virtual std::unique_ptr<ui::SimpleMenuModel> CreateMenuToMove(
      const std::vector<tabs::TabHandle>& tabs) = 0;
  virtual std::optional<int> GetPinLabel(
      const std::vector<tabs::TabHandle>& tabs) const = 0;
  virtual bool TogglePins(const std::vector<tabs::TabHandle>& tabs) = 0;
  virtual std::optional<content::StoragePartitionConfig> GetPartition()
      const = 0;
  virtual bool HasSpace(const GURL& url) const = 0;
  virtual bool LeavesNewTabFor(const GURL& url) const = 0;
  virtual base::ScopedClosureRunner Route(NavigateParams* params) = 0;
  virtual bool OpenElsewhere(NavigateParams params) = 0;
  // Returns the site that the menu is about, or an empty string.
  virtual std::string GetSiteForMenu(
      const std::vector<tabs::TabHandle>& tabs) const = 0;
  virtual std::unique_ptr<ui::SimpleMenuModel> CreateMenuForSite(
      const std::string& site) = 0;
  virtual SessionData GetData(const tabs::TabInterface* tab) const = 0;

 private:
  static const TabSpaces* From(const tabs::TabInterface* tab);
  static TabSpaces* From(const std::vector<tabs::TabHandle>& tabs);
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_TAB_SPACES_H_
