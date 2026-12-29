// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_FOLDERS_WINDOW_FOLDERS_H_
#define CHROME_BROWSER_UI_MUNKIN_FOLDERS_WINDOW_FOLDERS_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "chrome/browser/ui/munkin/folders/folder_tree.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/munkin/folders/tab_sleep.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "ui/gfx/geometry/point.h"

class BrowserWindowInterface;
class TabStripModel;

namespace views {
class View;
}  // namespace views

namespace munkin {

// The folders of a window. It keeps the ones that are inside others right after
// them, which is the only thing that says where they are.
class WindowFolders : public Folders, public TabStripModelObserver {
 public:
  explicit WindowFolders(BrowserWindowInterface* browser);
  WindowFolders(const WindowFolders&) = delete;
  WindowFolders& operator=(const WindowFolders&) = delete;
  ~WindowFolders() override;

  // Gives folders to `browser`, whose view is `browser_view`, if it's a normal
  // window.
  static void AddTo(views::View* browser_view, BrowserWindowInterface* browser);

  // Returns the folders of `browser`, or null if it doesn't have them.
  static WindowFolders* From(BrowserWindowInterface* browser);

  void SetIcon(const tab_groups::TabGroupId& group, const std::string& icon);
  void SetIsStrip(const tab_groups::TabGroupId& group, bool is_strip);

  // Returns whether there can be another folder inside `group`.
  bool CanAddSubfolder(const tab_groups::TabGroupId& group) const;
  // Adds one with a new tab, and asks for its name.
  void AddSubfolder(const tab_groups::TabGroupId& group);

  // Puts all the tabs of `group` to sleep, with the ones of the folders inside.
  void SleepTabsOf(const tab_groups::TabGroupId& group);

  // Folders:
  void SaveStripState(tabs::TabInterface* tab) override;

 private:
  // One of the things in the list of a space: a folder, a tab or a split.
  struct Item {
    std::optional<tab_groups::TabGroupId> group;
    std::vector<tabs::TabInterface*> tabs;
  };
  // The list of a space. Each item has its row.
  struct List {
    std::vector<Item> items;
    std::vector<FolderRow> rows;
  };
  // Where a folder is.
  struct Position {
    raw_ptr<const List> list;
    size_t row;
  };

  struct FolderDrag {
    tab_groups::TabGroupId group;
    int start_level = 0;
    int start_x = 0;
    // The folders inside it, which aren't shown until it ends.
    std::vector<tab_groups::TabGroupId> inside;
    // How many levels they have.
    int depth = 0;
  };
  struct TabDrag {
    tabs::TabHandle tab;
    int start_x = 0;
    // The one before it, if dropping it here makes a folder with it.
    tabs::TabHandle partner;
  };

  // The folders inside the one that's being dragged, if there are any.
  bool IsInsideDragged(const tab_groups::TabGroupId& group) const;

  // Folders:
  std::vector<tabs::TabHandle> ListTabs(
      const tab_groups::TabGroupId& group) const override;
  bool IsShown() const override;
  bool ShouldSleep(const tabs::TabInterface* tab) const override;
  bool IsSleeping(const tabs::TabInterface* tab) const override;
  bool Sleep(const std::vector<tabs::TabHandle>& tabs) override;
  bool OnBeforeUnloadFired(tabs::TabInterface* tab,
                           bool proceed,
                           bool closing_window) override;
  void Drag(const std::optional<tab_groups::TabGroupId>& group,
            tabs::TabInterface* tab,
            const gfx::Point& point_in_screen) override;
  void EndDrag(bool is_canceled) override;
  bool IsMakingFolder(const tabs::TabInterface* tab) const override;
  void Restore(tabs::TabInterface* tab, const std::string& value) override;
  void Restore(const tab_groups::TabGroupId& group,
               const std::string& value) override;
  std::vector<tabs::TabHandle> AddSubfolders(
      const std::vector<tabs::TabHandle>& tabs) const override;
  std::vector<tab_groups::TabGroupId> Lift(
      const std::vector<tab_groups::TabGroupId>& groups) override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnTabGroupChanged(const TabGroupChange& change) override;
  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override;
  void TabGroupedStateChanged(TabStripModel* tab_strip_model,
                              std::optional<tab_groups::TabGroupId> old_group,
                              std::optional<tab_groups::TabGroupId> new_group,
                              tabs::TabInterface* tab,
                              int index) override;
  void OnSplitTabChanged(const SplitTabChange& change) override;

  // Returns the lists of the spaces, without the folders that are inside the
  // one that's being dragged.
  std::vector<List> GetLists() const;
  static std::optional<Position> Find(const std::vector<List>& lists,
                                      const tab_groups::TabGroupId& group);
  // Returns the last tab of the folder at `row`, or of the ones inside, without
  // counting the rows from `first_skipped` until `last_skipped`.
  static tabs::TabInterface* GetLastTab(const List& list,
                                        size_t row,
                                        size_t first_skipped,
                                        size_t last_skipped);
  // Returns whether `group` was inside any of the ones in the rows of `list`
  // right before `row`, without tabs between them.
  bool WasInsideBefore(const List& list,
                       size_t row,
                       const tab_groups::TabGroupId& group) const;

  // Finds out how the folders have to be shown now, and shows them so.
  void Update();
  void UpdateLook(const tab_groups::TabGroupId& group, const Look& look);
  // The tab strip may not have followed the model yet.
  void UpdateViewsSoon();
  void UpdateViews();

  // Puts in order what a change has left where it can't be.
  void Tidy();
  void TidySoon(base::TimeDelta delay = base::TimeDelta());
  // Moves the tabs that are between a folder and one inside it. Returns whether
  // it has changed something.
  bool TidyLooseTabs();
  bool TidyLooseTabs(const List& list, size_t first, size_t next_folder);
  void TidyLevels();

  void DragFolder(const tab_groups::TabGroupId& group, int x);
  void DragTab(tabs::TabInterface* tab, int x);
  void FinishDrag();
  // Puts what's inside `group`, which has been moved, after it again. It had
  // `old_level` before. `is_shifted` is whether it may have been moved without
  // counting them.
  void BringInside(const tab_groups::TabGroupId& group,
                   const std::vector<tab_groups::TabGroupId>& inside,
                   int old_level,
                   bool is_shifted);

  void MoveAfter(const tab_groups::TabGroupId& group,
                 const tabs::TabInterface* tab);
  void MoveAfter(const std::vector<tabs::TabInterface*>& loose_tabs,
                 const tabs::TabInterface* tab);
  std::vector<int> GetIndices(
      const std::vector<tabs::TabInterface*>& tabs) const;

  void SetLevel(const tab_groups::TabGroupId& group, int level);
  void SaveInSession(const tab_groups::TabGroupId& group);
  void SaveInSession(tabs::TabInterface* tab, const std::string& value);
  void SaveInSession(tabs::TabInterface* tab,
                     const std::string& key,
                     const std::string& value);

  void ExpandActiveFolder();

  bool IsTidyingAllowed() const;
  TabStripModel* model() const;

  const raw_ref<BrowserWindowInterface> browser_;

  TabSleep sleep_;

  // What the session remembered of the folders that these tabs will enter.
  std::map<tabs::TabHandle, std::string> restored_;

  // The folders that these tabs have left, until they're put in order.
  std::map<tabs::TabHandle, tab_groups::TabGroupId> left_folders_;

  // What was inside each folder the last time that everything was in order.
  std::map<tab_groups::TabGroupId, std::vector<tab_groups::TabGroupId>> inside_;
  // The folders that something else has moved, until what's inside follows.
  std::set<tab_groups::TabGroupId> moved_;
  bool is_moving_ = false;

  // The ones whose views have to change.
  std::set<tab_groups::TabGroupId> changed_;

  std::optional<FolderDrag> folder_drag_;
  std::optional<TabDrag> tab_drag_;

  bool is_tidy_scheduled_ = false;
  bool is_update_scheduled_ = false;

  base::CallbackListSubscription spaces_subscription_;
  base::CallbackListSubscription mode_will_change_subscription_;
  base::CallbackListSubscription mode_subscription_;
  ui::ScopedUnownedUserData<Folders> scoped_unowned_user_data_;
  base::WeakPtrFactory<WindowFolders> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_FOLDERS_WINDOW_FOLDERS_H_
