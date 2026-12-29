// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_WINDOW_STRIPS_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_WINDOW_STRIPS_H_

#include <stddef.h>

#include <map>
#include <optional>
#include <set>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "chrome/browser/ui/munkin/strip/strip_layout.h"
#include "chrome/browser/ui/munkin/strip/strips.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class TabStripModel;

namespace munkin {

// Which tabs of a window are in the strips of their folders.
class WindowStrips : public Strips, public TabStripModelObserver {
 public:
  // The strip of the active tab.
  struct Shown {
    tab_groups::TabGroupId group;
    std::vector<tabs::TabInterface*> tabs;
    // How the page of each one is.
    std::vector<StripPage> pages;
    // The index of the active one.
    size_t active = 0;
    // Whether the active tab is really a glance over the page of that one.
    bool is_covered = false;
    // Whether that page takes the whole screen, and the other ones can't be
    // seen.
    bool is_fullscreen = false;
    // Where the view is, and the indices of the ones that it shows.
    int offset = 0;
    std::vector<size_t> in_view;
  };

  explicit WindowStrips(BrowserWindowInterface* browser);
  WindowStrips(const WindowStrips&) = delete;
  WindowStrips& operator=(const WindowStrips&) = delete;
  ~WindowStrips() override;

  // Returns the strip that the window has to show, if the active tab is in one.
  std::optional<Shown> GetShown() const;

  // Runs `callback` some time after what GetShown() returns may have changed.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

  // Remembers what's shown, or that there's no strip.
  void SetShown(const std::optional<Shown>& shown);

  // Moves the view of the strip to its next place, or the previous one.
  void MoveView(bool forward);

  // While it's held, the view only moves if it doesn't show the active page at
  // all. It's for a page that's being pressed.
  void SetIsHeld(bool is_held) { is_held_ = is_held; }

 private:
  // Where the view of a strip was, and what was in it.
  struct View {
    std::vector<tabs::TabHandle> tabs;
    std::vector<StripPage> pages;
    int offset = 0;
  };

  // Strips:
  bool IsEnabled() const override;
  void ToggleStrip(const tab_groups::TabGroupId& group) override;
  bool PutSideBySide(std::vector<int> indices) override;
  bool IsTabInView(const tabs::TabInterface* tab) const override;
  std::vector<PageInView> GetPagesBehind() const override;
  bool TakeTabOut(tabs::TabInterface* tab) override;
  void SetWhole(tabs::TabInterface* tab, bool is_whole) override;
  void Run(int command_id) override;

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

  // Moves `tab` right before or after `other`, into `group` if there's one.
  void MoveBeside(tabs::TabInterface* tab,
                  tabs::TabInterface* other,
                  bool is_after,
                  std::optional<tab_groups::TabGroupId> group);

  // Makes strips of Chromium's split views, like the ones of a session from
  // before there were any.
  void ConvertSplits();
  void ConvertSplitsSoon(base::TimeDelta delay = base::TimeDelta());

  void Activate(tabs::TabInterface* tab);
  void SetOut(tabs::TabInterface* tab, bool is_out);
  void SetTabsInView(std::set<tabs::TabHandle> tabs);

  void Update();
  void UpdateSoon();

  TabStripModel* model() const;

  const raw_ref<BrowserWindowInterface> browser_;

  std::map<tab_groups::TabGroupId, View> views_;
  std::set<tabs::TabHandle> tabs_in_view_;

  bool is_held_ = false;
  bool is_update_scheduled_ = false;
  bool is_conversion_scheduled_ = false;

  base::RepeatingClosureList changed_callbacks_;
  base::CallbackListSubscription folders_subscription_;
  ui::ScopedUnownedUserData<Strips> scoped_unowned_user_data_;
  base::WeakPtrFactory<WindowStrips> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_WINDOW_STRIPS_H_
