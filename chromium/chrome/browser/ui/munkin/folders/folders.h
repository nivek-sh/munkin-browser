// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDERS_H_
#define CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDERS_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}  // namespace content

namespace gfx {
class Point;
}  // namespace gfx

namespace munkin {

// What Chromium's code needs from the folders of a window. A folder is a tab
// group that also has an icon and a level, which is how deep it is inside other
// ones, as in folder_tree.h. Only the vertical tabs show the levels, and only
// there tabs are put to sleep and closed folders keep showing the tab that's
// being viewed. Popups and apps don't have folders.
class Folders {
 public:
  DECLARE_USER_DATA(Folders);

  using SessionData = std::map<std::string, std::string>;

  // How a folder is shown.
  struct Look {
    bool operator==(const Look&) const = default;

    int level = 0;
    // Whether the folder that it's in, or one further out, is closed. Then it's
    // only shown if it has the tab that's being viewed, without its header.
    bool is_in_closed = false;
    // Whether it isn't shown at all, because it follows one that's being
    // dragged.
    bool is_hidden = false;
    // How many tabs it has, along with the ones of the folders inside.
    int tab_count = 0;
  };

  // How far each level is from the previous one.
  static constexpr int kIndent = 14;

  virtual ~Folders();

  static Look GetLook(const tab_groups::TabGroupId& group);
  // Returns the id of the icon that someone has chosen, or an empty string.
  static std::string GetIcon(const tab_groups::TabGroupId& group);
  // Returns whether its pages are shown side by side, as in strips.h.
  static bool IsStrip(const tab_groups::TabGroupId& group);

  // Runs `callback` when `group` has to be shown in another way.
  static base::CallbackListSubscription RegisterChanged(
      const tab_groups::TabGroupId& group,
      base::RepeatingClosure callback);
  // Runs `callback` when any of them has to.
  static base::CallbackListSubscription RegisterAnyChanged(
      base::RepeatingClosure callback);

  // Returns the tabs of `group` and of the folders inside, in order.
  static std::vector<tabs::TabHandle> GetTabsOf(
      BrowserWindowInterface* browser,
      const tab_groups::TabGroupId& group);

  // Returns whether `browser` has vertical tabs, and folders like these.
  static bool IsShownIn(const BrowserWindowInterface* browser);

  // Returns whether `tab` is the one that's being viewed, or part of it.
  static bool IsTabViewed(const tabs::TabInterface* tab);
  // Returns whether the folder of `tab`, or one that it's in, is closed.
  static bool IsInClosedFolder(const tabs::TabInterface* tab);

  // Returns whether `tab` is in a folder where closing it puts it to sleep.
  static bool CanSleep(const tabs::TabInterface* tab);
  // Returns whether it already is.
  static bool IsAsleep(const tabs::TabInterface* tab);
  // Puts `tabs`, which the user is closing, to sleep. Returns false without
  // doing it if they have to be closed instead.
  static bool PutToSleep(const std::vector<tabs::TabHandle>& tabs);
  // Called when the beforeunload handlers of `contents` are done. Returns
  // whether they ran to put it to sleep.
  static bool HandleBeforeUnloadFired(content::WebContents* contents,
                                      bool proceed,
                                      bool closing_window);

  // Tells that `tab` is being dragged, along with its `group` if it's by the
  // header.
  static void OnDragged(const std::optional<tab_groups::TabGroupId>& group,
                        tabs::TabInterface* tab,
                        const gfx::Point& point_in_screen);
  static void OnDragEnded(bool is_canceled);
  // Returns how far a tab outside of folders is, which is only when dropping it
  // would make a folder with the one before.
  static int GetTabIndent(const tabs::TabInterface* tab);

  // Returns what the session has to remember about the tab with `contents`.
  static SessionData GetSessionData(content::WebContents* contents);
  // Gives back what the session remembered to the folder of `tab`, or to the
  // one that it enters next.
  static void RestoreTab(tabs::TabInterface* tab, const SessionData& data);
  static void RestoreFolder(BrowserWindowInterface* browser,
                            const tab_groups::TabGroupId& group,
                            const SessionData& data);

  // Returns `tabs` with the ones of the folders inside theirs, for the folders
  // that they fill.
  static std::vector<tabs::TabHandle> WithSubfolders(
      BrowserWindowInterface* browser,
      const std::vector<tabs::TabHandle>& tabs);
  // Takes `groups` out of the folders that aren't among them, and returns them
  // with each one before what's inside it.
  static std::vector<tab_groups::TabGroupId> MoveToTop(
      BrowserWindowInterface* browser,
      const std::vector<tab_groups::TabGroupId>& groups);

 protected:
  // What each folder has, apart from what Chromium does.
  struct Folder {
    int level = 0;
    std::string icon;
    bool is_strip = false;
    Look look;
  };

  static constexpr char kSessionKey[] = "munkin.folder";

  // The folders of all windows, so that they keep what they have when they go
  // from one to another.
  static std::map<tab_groups::TabGroupId, Folder>& GetAll();
  static std::string GetSessionValue(const tab_groups::TabGroupId& group);
  static void NotifyChanged(const std::set<tab_groups::TabGroupId>& groups);

  virtual std::vector<tabs::TabHandle> ListTabs(
      const tab_groups::TabGroupId& group) const = 0;
  virtual bool IsShown() const = 0;
  virtual bool ShouldSleep(const tabs::TabInterface* tab) const = 0;
  virtual bool IsSleeping(const tabs::TabInterface* tab) const = 0;
  virtual bool Sleep(const std::vector<tabs::TabHandle>& tabs) = 0;
  virtual bool OnBeforeUnloadFired(tabs::TabInterface* tab,
                                   bool proceed,
                                   bool closing_window) = 0;
  virtual void Drag(const std::optional<tab_groups::TabGroupId>& group,
                    tabs::TabInterface* tab,
                    const gfx::Point& point_in_screen) = 0;
  virtual void EndDrag(bool is_canceled) = 0;
  virtual bool IsMakingFolder(const tabs::TabInterface* tab) const = 0;
  // Remembers in the session what tab_strip_state.h says about `tab`.
  virtual void SaveStripState(tabs::TabInterface* tab) = 0;
  virtual void Restore(tabs::TabInterface* tab, const std::string& value) = 0;
  virtual void Restore(const tab_groups::TabGroupId& group,
                       const std::string& value) = 0;
  virtual std::vector<tabs::TabHandle> AddSubfolders(
      const std::vector<tabs::TabHandle>& tabs) const = 0;
  virtual std::vector<tab_groups::TabGroupId> Lift(
      const std::vector<tab_groups::TabGroupId>& groups) = 0;

 private:
  static Folders* From(const tabs::TabInterface* tab);
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDERS_H_
