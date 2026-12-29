// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/window_strips.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "base/containers/map_util.h"
#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_restore.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/exclusive_access/exclusive_access_manager.h"
#include "chrome/browser/ui/exclusive_access/fullscreen_controller.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/munkin/folders/tab_sleep.h"
#include "chrome/browser/ui/munkin/folders/window_folders.h"
#include "chrome/browser/ui/munkin/glance/glances.h"
#include "chrome/browser/ui/munkin/spaces/listed_tabs.h"
#include "chrome/browser/ui/munkin/strip/strip_commands.h"
#include "chrome/browser/ui/munkin/strip/strip_prefs.h"
#include "chrome/browser/ui/munkin/strip/tab_strip_state.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "components/prefs/pref_service.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/tabs/public/split_tab_data.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

namespace {

// How long to wait for a drag, or for a session that's being restored.
constexpr base::TimeDelta kRetryDelay = base::Milliseconds(150);

}  // namespace

WindowStrips::WindowStrips(BrowserWindowInterface* browser)
    : browser_(*browser),
      scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {
  model()->AddObserver(this);
  folders_subscription_ = Folders::RegisterAnyChanged(
      base::BindRepeating(&WindowStrips::UpdateSoon, base::Unretained(this)));
}

WindowStrips::~WindowStrips() = default;

std::optional<WindowStrips::Shown> WindowStrips::GetShown() const {
  tabs::TabInterface* const active =
      model()->empty() ? nullptr : model()->GetActiveTab();
  tabs::TabInterface* const viewed =
      active ? Glances::GetListedTab(active) : nullptr;
  if (!viewed || !viewed->GetGroup() || viewed->IsSplit() ||
      !Folders::IsStrip(*viewed->GetGroup()) || !IsEnabled()) {
    return std::nullopt;
  }
  Shown shown = {.group = *viewed->GetGroup(), .is_covered = viewed != active};
  for (tabs::TabInterface* tab : *model()) {
    if (tab->GetGroup() != shown.group || tab->IsSplit() ||
        Glances::GetBase(tab)) {
      continue;
    }
    const TabStripState state = GetTabStripState(tab->GetHandle());
    if (tab == viewed) {
      shown.active = shown.tabs.size();
    } else if (state.is_out) {
      continue;
    }
    shown.tabs.push_back(tab);
    shown.pages.push_back({.is_whole = state.is_whole});
  }

  // The view stays where it was, as seen from the page that's used if it was
  // there, or from the first one that was.
  if (const View* const view = base::FindOrNull(views_, shown.group)) {
    const auto find_in = [&](size_t index) -> std::optional<size_t> {
      const auto it =
          std::ranges::find(view->tabs, shown.tabs[index]->GetHandle());
      if (it == view->tabs.end()) {
        return std::nullopt;
      }
      const size_t old_index = it - view->tabs.begin();
      return TouchesStripView(view->pages, old_index, view->offset)
                 ? std::optional(old_index)
                 : std::nullopt;
    };
    const auto follow = [&](size_t index) {
      const std::optional<size_t> old_index = find_in(index);
      if (old_index) {
        shown.offset = GetStripStart(shown.pages, index) + view->offset -
                       GetStripStart(view->pages, *old_index);
      }
      return old_index.has_value();
    };
    if (!follow(shown.active)) {
      for (size_t i = 0; i < shown.tabs.size() && !follow(i); ++i) {
      }
    }
  }
  if (!is_held_ || !TouchesStripView(shown.pages, shown.active, shown.offset)) {
    shown.offset = GetStripOffset(shown.pages, shown.active, shown.offset);
  }

  shown.is_fullscreen =
      !shown.is_covered && ExclusiveAccessManager::From(&browser_.get())
                               ->fullscreen_controller()
                               ->IsTabFullscreen();
  if (shown.is_fullscreen) {
    shown.in_view = {shown.active};
    return shown;
  }
  for (size_t i = 0; i < shown.tabs.size(); ++i) {
    if (TouchesStripView(shown.pages, i, shown.offset)) {
      shown.in_view.push_back(i);
    }
  }
  return shown;
}

base::CallbackListSubscription WindowStrips::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

void WindowStrips::SetShown(const std::optional<Shown>& shown) {
  std::set<tabs::TabHandle> in_view;
  if (shown) {
    View& view = views_[shown->group];
    view.tabs.clear();
    for (const tabs::TabInterface* tab : shown->tabs) {
      view.tabs.push_back(tab->GetHandle());
    }
    view.pages = shown->pages;
    view.offset = shown->offset;
    for (const size_t index : shown->in_view) {
      in_view.insert(shown->tabs[index]->GetHandle());
    }
  }
  SetTabsInView(std::move(in_view));
}

void WindowStrips::MoveView(bool forward) {
  std::optional<Shown> shown = GetShown();
  if (!shown || shown->is_covered || shown->is_fullscreen) {
    return;
  }
  const int offset = forward
                         ? GetNextStripOffset(shown->pages, shown->offset)
                         : GetPreviousStripOffset(shown->pages, shown->offset);
  if (offset == shown->offset) {
    return;
  }
  SetShown(shown);
  views_[shown->group].offset = offset;
  Activate(
      shown->tabs[GetPageInStripView(shown->pages, shown->active, offset)]);
  Update();
}

bool WindowStrips::IsEnabled() const {
  return browser_->GetProfile()->GetPrefs()->GetBoolean(kStripPref);
}

void WindowStrips::ToggleStrip(const tab_groups::TabGroupId& group) {
  WindowFolders* const folders = WindowFolders::From(&browser_.get());
  if (!folders) {
    return;
  }
  const bool is_strip = !Folders::IsStrip(group);
  tabs::TabInterface* const viewed =
      Glances::GetListedTab(model()->GetActiveTab());
  tabs::TabInterface* last_used = nullptr;
  for (tabs::TabInterface* tab : *model()) {
    if (tab->GetGroup() != group || Glances::GetBase(tab)) {
      continue;
    }
    const bool is_asleep =
        tab != viewed && TabSleep::IsAsleep(tab->GetContents());
    SetOut(tab, is_strip && is_asleep);
    const auto get_rank = [](tabs::TabInterface* tab) {
      return std::pair(!TabSleep::IsAsleep(tab->GetContents()),
                       tab->GetContents()->GetLastActiveTimeTicks());
    };
    if (!last_used || get_rank(tab) > get_rank(last_used)) {
      last_used = tab;
    }
  }
  folders->SetIsStrip(group, is_strip);
  if (is_strip && last_used && viewed->GetGroup() != group) {
    Activate(last_used);
  }
  UpdateSoon();
}

bool WindowStrips::PutSideBySide(std::vector<int> indices) {
  WindowFolders* const folders = WindowFolders::From(&browser_.get());
  if (!folders || !IsEnabled() || indices.empty() || indices.size() > 2) {
    return false;
  }
  tabs::TabInterface* const first = Glances::GetListedTab(
      indices.size() == 1 ? model()->GetActiveTab()
                          : model()->GetTabAtIndex(indices.front()));
  tabs::TabInterface* const second = model()->GetTabAtIndex(indices.back());
  if (!first || first == second || first->IsSplit() || second->IsSplit() ||
      first->IsPinned() || second->IsPinned() || Glances::GetBase(second)) {
    return false;
  }

  // Their folder is the one of the first, or a new one in its place.
  std::optional<tab_groups::TabGroupId> group = first->GetGroup();
  const bool is_after =
      model()->GetIndexOfTab(second) > model()->GetIndexOfTab(first);
  if (group && second->GetGroup() != group) {
    model()->AddToExistingGroup({model()->GetIndexOfTab(second)}, *group);
  }
  MoveBeside(second, first, is_after, group);
  if (!group) {
    indices = {model()->GetIndexOfTab(first), model()->GetIndexOfTab(second)};
    std::ranges::sort(indices);
    group = model()->AddToNewGroup(indices);
  }

  if (!Folders::IsStrip(*group)) {
    for (tabs::TabInterface* tab : *model()) {
      if (tab->GetGroup() == group && tab != first && tab != second) {
        SetOut(tab, TabSleep::IsAsleep(tab->GetContents()));
      }
    }
    folders->SetIsStrip(*group, true);
  }
  // Two whole pages wouldn't fit in the view.
  for (tabs::TabInterface* tab : {first, second}) {
    SetOut(tab, false);
    SetWhole(tab, false);
  }
  // What's done next is only for one of them.
  if (model()->selection_model().size() > 1) {
    model()->ActivateTab(model()->GetActiveTab());
  }
  UpdateSoon();
  return true;
}

bool WindowStrips::IsTabInView(const tabs::TabInterface* tab) const {
  return tabs_in_view_.contains(tab->GetHandle());
}

std::vector<Strips::PageInView> WindowStrips::GetPagesBehind() const {
  std::vector<PageInView> pages;
  if (const std::optional<Shown> shown = GetShown();
      shown && shown->is_covered) {
    for (const size_t index : shown->in_view) {
      pages.push_back(
          {.tab = shown->tabs[index],
           .start = GetStripStart(shown->pages, index) - shown->offset,
           .is_whole = shown->pages[index].is_whole});
    }
  }
  return pages;
}

bool WindowStrips::TakeTabOut(tabs::TabInterface* tab) {
  if (!tab->GetGroup() || !Folders::IsStrip(*tab->GetGroup())) {
    return false;
  }
  const std::optional<Shown> shown = GetShown();
  SetOut(tab, true);
  tabs::TabInterface* next = nullptr;
  if (shown && shown->tabs[shown->active] == tab && shown->tabs.size() > 1) {
    next = shown->active + 1 < shown->tabs.size()
               ? shown->tabs[shown->active + 1]
               : shown->tabs[shown->active - 1];
    Activate(next);
  }
  // Nothing can be showing its page when it goes.
  Update();
  return next;
}

void WindowStrips::SetWhole(tabs::TabInterface* tab, bool is_whole) {
  TabStripState state = GetTabStripState(tab->GetHandle());
  if (state.is_whole == is_whole) {
    return;
  }
  state.is_whole = is_whole;
  SetTabStripState(tab->GetHandle(), state);
  if (WindowFolders* const folders = WindowFolders::From(&browser_.get())) {
    folders->SaveStripState(tab);
  }
  UpdateSoon();
}

void WindowStrips::Run(int command_id) {
  const std::optional<Shown> shown = GetShown();
  if (!shown || shown->is_covered) {
    return;
  }
  tabs::TabInterface* const tab = shown->tabs[shown->active];
  tabs::TabInterface* const previous =
      shown->active > 0 ? shown->tabs[shown->active - 1] : nullptr;
  tabs::TabInterface* const next = shown->active + 1 < shown->tabs.size()
                                       ? shown->tabs[shown->active + 1]
                                       : nullptr;
  if (command_id == kPreviousStripPageCommand && previous) {
    Activate(previous);
  } else if (command_id == kNextStripPageCommand && next) {
    Activate(next);
  } else if (command_id == kMoveStripPageBackCommand && previous) {
    MoveBeside(tab, previous, /*is_after=*/false, shown->group);
  } else if (command_id == kMoveStripPageForwardCommand && next) {
    MoveBeside(tab, next, /*is_after=*/true, shown->group);
  } else if (command_id == kWholeStripPageCommand) {
    SetWhole(tab, true);
  } else if (command_id == kHalfStripPageCommand) {
    SetWhole(tab, false);
  }
}

void WindowStrips::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (change.type() == TabStripModelChange::kRemoved) {
    for (const auto& removed : change.GetRemove()->contents) {
      tabs_in_view_.erase(removed.tab->GetHandle());
      // The ones that go to another window keep how they are.
      if (removed.remove_reason == TabRemovedReason::kDeleted) {
        SetTabStripState(removed.tab->GetHandle(), TabStripState());
      }
    }
  }
  if (tab_strip_model->empty() || tab_strip_model->closing_all()) {
    return;
  }
  if (selection.active_tab_changed() && selection.new_tab) {
    SetOut(Glances::GetListedTab(selection.new_tab), false);
  }
  UpdateSoon();
}

void WindowStrips::OnTabGroupChanged(const TabGroupChange& change) {
  if (change.type == TabGroupChange::kClosed) {
    views_.erase(change.group);
  }
  UpdateSoon();
}

void WindowStrips::OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) {
  // A split view that isn't pinned anymore can be a strip.
  if (tab->IsSplit()) {
    ConvertSplitsSoon();
  }
  UpdateSoon();
}

void WindowStrips::TabGroupedStateChanged(
    TabStripModel* tab_strip_model,
    std::optional<tab_groups::TabGroupId> old_group,
    std::optional<tab_groups::TabGroupId> new_group,
    tabs::TabInterface* tab,
    int index) {
  UpdateSoon();
}

void WindowStrips::OnSplitTabChanged(const SplitTabChange& change) {
  if (change.type == SplitTabChange::Type::kAdded) {
    ConvertSplitsSoon();
  }
  UpdateSoon();
}

void WindowStrips::MoveBeside(tabs::TabInterface* tab,
                              tabs::TabInterface* other,
                              bool is_after,
                              std::optional<tab_groups::TabGroupId> group) {
  const int from = model()->GetIndexOfTab(tab);
  const int other_index = model()->GetIndexOfTab(other);
  // It leaves its place first, which moves the ones after it.
  const int to =
      other_index + (is_after ? 1 : 0) - (from < other_index ? 1 : 0);
  if (from != to || tab->GetGroup() != group) {
    model()->MoveWebContentsAt(from, to, /*select_after_move=*/false, group);
  }
}

void WindowStrips::ConvertSplits() {
  is_conversion_scheduled_ = false;
  if (model()->empty() || model()->closing_all() || !IsEnabled()) {
    return;
  }
  if (!model()->delegate()->IsTabStripEditable() ||
      SessionRestore::IsRestoring(browser_->GetProfile())) {
    ConvertSplitsSoon(kRetryDelay);
    return;
  }
  std::set<split_tabs::SplitTabId> splits;
  for (const tabs::TabInterface* tab : *model()) {
    if (tab->IsSplit() && !tab->IsPinned()) {
      splits.insert(*tab->GetSplit());
    }
  }
  for (const split_tabs::SplitTabId& split : splits) {
    const std::vector<tabs::TabInterface*> tabs =
        model()->GetSplitData(split)->ListTabs();
    model()->RemoveSplit(split);
    std::vector<int> indices;
    for (const tabs::TabInterface* tab : tabs) {
      indices.push_back(model()->GetIndexOfTab(tab));
    }
    PutSideBySide(std::move(indices));
  }
}

void WindowStrips::ConvertSplitsSoon(base::TimeDelta delay) {
  if (is_conversion_scheduled_) {
    return;
  }
  is_conversion_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&WindowStrips::ConvertSplits, weak_factory_.GetWeakPtr()),
      delay);
}

void WindowStrips::Activate(tabs::TabInterface* tab) {
  if (tab != model()->GetActiveTab()) {
    model()->ActivateTab(tab);
  }
}

void WindowStrips::SetOut(tabs::TabInterface* tab, bool is_out) {
  TabStripState state = GetTabStripState(tab->GetHandle());
  if (state.is_out == is_out) {
    return;
  }
  state.is_out = is_out;
  SetTabStripState(tab->GetHandle(), state);
  if (WindowFolders* const folders = WindowFolders::From(&browser_.get())) {
    folders->SaveStripState(tab);
  }
}

void WindowStrips::SetTabsInView(std::set<tabs::TabHandle> tabs) {
  if (tabs_in_view_ == tabs) {
    return;
  }
  std::vector<tabs::TabHandle> changed;
  std::ranges::set_symmetric_difference(tabs_in_view_, tabs,
                                        std::back_inserter(changed));
  tabs_in_view_ = std::move(tabs);
  for (const tabs::TabHandle handle : changed) {
    if (const tabs::TabInterface* const tab = handle.Get()) {
      RepaintTab(&browser_.get(), tab);
    }
  }
}

void WindowStrips::Update() {
  is_update_scheduled_ = false;
  if (model()->empty() || model()->closing_all()) {
    return;
  }
  // The pages get the shortcuts when there's nothing to do with them.
  const std::optional<Shown> shown = GetShown();
  for (const int command : kStripCommands) {
    chrome::UpdateCommandEnabled(&browser_.get(), command, shown.has_value());
  }
  changed_callbacks_.Notify();
}

void WindowStrips::UpdateSoon() {
  if (is_update_scheduled_) {
    return;
  }
  is_update_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&WindowStrips::Update, weak_factory_.GetWeakPtr()));
}

TabStripModel* WindowStrips::model() const {
  return browser_->GetTabStripModel();
}

}  // namespace munkin
