// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/window_folders.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <string_view>
#include <utility>

#include "base/auto_reset.h"
#include "base/containers/map_util.h"
#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_restore.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/folders/folder_prefs.h"
#include "chrome/browser/ui/munkin/glance/glances.h"
#include "chrome/browser/ui/munkin/spaces/listed_tabs.h"
#include "chrome/browser/ui/munkin/spaces/spaces_drop_target.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/munkin/strip/tab_strip_state.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_group.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/class_property.h"
#include "ui/gfx/range/range.h"
#include "ui/views/view.h"
#include "url/gurl.h"
#include "url/url_constants.h"

DEFINE_UI_CLASS_PROPERTY_TYPE(munkin::WindowFolders*)

namespace munkin {

namespace {

DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(WindowFolders, kWindowFoldersKey)

// How long to wait for a drag, or for a session that's being restored.
constexpr base::TimeDelta kRetryDelay = base::Milliseconds(150);

// How far to the side a tab goes to make a folder with the one before, which is
// more than what a hand moves by itself.
constexpr int kMakeFolderDistance = 24;

// How far to the side a folder goes for each level.
constexpr int kLevelDistance = 16;

// Returns whether `contents` has nothing to come back to.
bool IsBlank(content::WebContents* contents) {
  const GURL& url = contents->GetVisibleURL();
  return url.is_empty() || url == chrome::kChromeUINewTabURL ||
         url == url::kAboutBlankURL;
}

}  // namespace

WindowFolders::WindowFolders(BrowserWindowInterface* browser)
    : browser_(*browser),
      sleep_(browser),
      scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {
  model()->AddObserver(this);

  if (SpacesService* const service =
          SpacesServiceFactory::GetForProfile(browser->GetProfile())) {
    if (WindowSpaces* const spaces = service->GetOrCreate(browser)) {
      spaces_subscription_ = spaces->RegisterChanged(
          base::BindRepeating(&WindowFolders::Update, base::Unretained(this)));
    }
  }

  if (auto* const state =
          tabs::VerticalTabStripStateController::From(browser)) {
    mode_will_change_subscription_ =
        state->RegisterOnModeWillChange(base::BindRepeating(
            [](WindowFolders* folders,
               tabs::VerticalTabStripStateController* state) {
              folders->ExpandActiveFolder();
            },
            base::Unretained(this)));
    mode_subscription_ = state->RegisterOnModeChanged(base::BindRepeating(
        [](WindowFolders* folders,
           tabs::VerticalTabStripStateController* state) { folders->Update(); },
        base::Unretained(this)));
  }
}

WindowFolders::~WindowFolders() = default;

// static
void WindowFolders::AddTo(views::View* browser_view,
                          BrowserWindowInterface* browser) {
  if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
    browser_view->SetProperty(kWindowFoldersKey,
                              std::make_unique<WindowFolders>(browser));
  }
}

// static
WindowFolders* WindowFolders::From(BrowserWindowInterface* browser) {
  return static_cast<WindowFolders*>(Get(browser->GetUnownedUserDataHost()));
}

void WindowFolders::SetIcon(const tab_groups::TabGroupId& group,
                            const std::string& icon) {
  GetAll()[group].icon = icon;
  SaveInSession(group);
  changed_.insert(group);
  UpdateViewsSoon();
}

void WindowFolders::SetIsStrip(const tab_groups::TabGroupId& group,
                               bool is_strip) {
  GetAll()[group].is_strip = is_strip;
  SaveInSession(group);
  changed_.insert(group);
  UpdateViewsSoon();
}

void WindowFolders::SaveStripState(tabs::TabInterface* tab) {
  SaveInSession(tab, kTabStripSessionKey,
                GetTabStripSessionValue(tab->GetHandle()));
}

bool WindowFolders::CanAddSubfolder(const tab_groups::TabGroupId& group) const {
  return IsShown() && GetLook(group).level < kMaxFolderLevel;
}

void WindowFolders::AddSubfolder(const tab_groups::TabGroupId& group) {
  const std::vector<tabs::TabHandle> tabs = ListTabs(group);
  if (tabs.empty()) {
    return;
  }
  const int level = GetLook(group).level + 1;
  const TabGroup* const parent = model()->group_model()->GetTabGroup(group);
  const tab_groups::TabGroupVisualData look = *parent->visual_data();
  if (look.is_collapsed()) {
    model()->ChangeTabGroupVisuals(
        group, tab_groups::TabGroupVisualData(look.title(), look.color(),
                                              /*is_collapsed=*/false));
  }
  const int count = model()->count();
  model()->delegate()->AddTabAt(GURL(),
                                model()->GetIndexOfTab(tabs.back().Get()) + 1,
                                /*foreground=*/true);
  tabs::TabInterface* const tab = model()->GetActiveTab();
  if (model()->count() == count || !tab || tab->GetGroup()) {
    return;
  }
  const tab_groups::TabGroupId added =
      model()->AddToNewGroup({model()->GetIndexOfTab(tab)});
  model()->ChangeTabGroupVisuals(
      added, tab_groups::TabGroupVisualData(std::u16string(), look.color()));
  SetLevel(added, level);
  Update();
  model()->OpenTabGroupEditor(added);
}

void WindowFolders::SleepTabsOf(const tab_groups::TabGroupId& group) {
  std::vector<tabs::TabInterface*> awake;
  const std::vector<tabs::TabHandle> tabs = ListTabs(group);
  for (const tabs::TabHandle handle : tabs) {
    tabs::TabInterface* const tab = handle.Get();
    if (!IsSleeping(tab) && !IsBlank(tab->GetContents())) {
      awake.push_back(tab);
    }
  }
  Glances::HandleUserClosingTabs(&browser_.get(), tabs);
  sleep_.Sleep(awake);
}

std::vector<tabs::TabHandle> WindowFolders::ListTabs(
    const tab_groups::TabGroupId& group) const {
  std::vector<tabs::TabHandle> tabs;
  const std::vector<List> lists = GetLists();
  if (const std::optional<Position> position = Find(lists, group)) {
    const size_t end = GetFolderEnd(position->list->rows, position->row);
    for (size_t row = position->row; row < end; ++row) {
      for (const tabs::TabInterface* tab : position->list->items[row].tabs) {
        tabs.push_back(tab->GetHandle());
      }
    }
  }
  return tabs;
}

bool WindowFolders::IsInsideDragged(const tab_groups::TabGroupId& group) const {
  return folder_drag_ && std::ranges::contains(folder_drag_->inside, group);
}

bool WindowFolders::IsShown() const {
  const auto* const state =
      tabs::VerticalTabStripStateController::From(&browser_.get());
  return state && state->ShouldDisplayVerticalTabs();
}

bool WindowFolders::ShouldSleep(const tabs::TabInterface* tab) const {
  return tab->GetGroup() && !tab->IsPinned() && IsShown() &&
         browser_->GetProfile()->GetPrefs()->GetBoolean(kSleepFolderTabsPref);
}

bool WindowFolders::IsSleeping(const tabs::TabInterface* tab) const {
  // The one that's viewed is waking up.
  return TabSleep::IsAsleep(tab->GetContents()) && !IsTabViewed(tab);
}

bool WindowFolders::Sleep(const std::vector<tabs::TabHandle>& tabs) {
  std::vector<tabs::TabInterface*> awake;
  std::vector<tabs::TabInterface*> all;
  for (const tabs::TabHandle handle : tabs) {
    tabs::TabInterface* const tab = handle.Get();
    if (!tab || !ShouldSleep(tab)) {
      return false;
    }
    // The tabs of a split are only shown together.
    const std::vector<tabs::TabInterface*> shown =
        tab->GetSplit() ? model()->GetSplitData(*tab->GetSplit())->ListTabs()
                        : std::vector<tabs::TabInterface*>{tab};
    for (tabs::TabInterface* other : shown) {
      if (!std::ranges::contains(all, other)) {
        all.push_back(other);
      }
    }
  }
  for (tabs::TabInterface* tab : all) {
    if (!IsSleeping(tab) && !tab->GetContents()->IsCrashed() &&
        !IsBlank(tab->GetContents())) {
      awake.push_back(tab);
    }
  }
  if (awake.empty()) {
    return false;
  }
  Glances::HandleUserClosingTabs(&browser_.get(), tabs);
  sleep_.Sleep(awake);
  return true;
}

bool WindowFolders::OnBeforeUnloadFired(tabs::TabInterface* tab,
                                        bool proceed,
                                        bool closing_window) {
  return sleep_.OnBeforeUnloadFired(tab, proceed, closing_window);
}

void WindowFolders::Drag(const std::optional<tab_groups::TabGroupId>& group,
                         tabs::TabInterface* tab,
                         const gfx::Point& point_in_screen) {
  if (!IsShown()) {
    return;
  }
  int x = base::i18n::IsRTL() ? -point_in_screen.x() : point_in_screen.x();
  if (SpacesDropTarget::Find(&browser_.get(), point_in_screen)) {
    // Going to another space isn't going into a folder.
    if (folder_drag_) {
      x = folder_drag_->start_x;
    } else if (tab_drag_) {
      x = tab_drag_->start_x;
    } else {
      return;
    }
  }
  if (group) {
    DragFolder(*group, x);
  } else if (tab) {
    DragTab(tab, x);
  }
}

void WindowFolders::EndDrag(bool is_canceled) {
  if (is_canceled) {
    if (folder_drag_) {
      SetLevel(folder_drag_->group, folder_drag_->start_level);
    }
    folder_drag_.reset();
    tab_drag_.reset();
    Update();
    return;
  }
  if (folder_drag_ || tab_drag_) {
    // What's being dragged isn't in its place yet.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&WindowFolders::FinishDrag, weak_factory_.GetWeakPtr()));
  }
}

bool WindowFolders::IsMakingFolder(const tabs::TabInterface* tab) const {
  return tab_drag_ && tab_drag_->tab == tab->GetHandle() &&
         tab_drag_->partner != tabs::TabHandle::Null();
}

void WindowFolders::Restore(tabs::TabInterface* tab, const std::string& value) {
  if (tab->GetGroup()) {
    Restore(*tab->GetGroup(), value);
  } else {
    restored_[tab->GetHandle()] = value;
  }
}

void WindowFolders::Restore(const tab_groups::TabGroupId& group,
                            const std::string& value) {
  Folder& folder = GetAll()[group];
  if (folder.level > 0 || !folder.icon.empty() || folder.is_strip) {
    return;
  }
  const std::vector<std::string_view> parts = base::SplitStringPiece(
      value, "|", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  int level = 0;
  if (parts.size() < 2 || !base::StringToInt(parts[0], &level)) {
    return;
  }
  folder.level = std::clamp(level, 0, kMaxFolderLevel);
  folder.icon = std::string(parts[1]);
  folder.is_strip = parts.size() > 2;
  SaveInSession(group);
  changed_.insert(group);
  Update();
  TidySoon();
}

std::vector<tabs::TabHandle> WindowFolders::AddSubfolders(
    const std::vector<tabs::TabHandle>& tabs) const {
  std::vector<tabs::TabHandle> all = tabs;
  for (const auto& [group, folders] : inside_) {
    const TabGroup* const data = model()->group_model()->GetTabGroup(group);
    if (folders.empty() || !data) {
      continue;
    }
    const gfx::Range range = data->ListTabs();
    bool has_all = true;
    for (size_t i = range.start(); i < range.end(); ++i) {
      has_all &= std::ranges::contains(
          tabs, model()->GetTabAtIndex(static_cast<int>(i))->GetHandle());
    }
    if (!has_all) {
      continue;
    }
    for (const tabs::TabInterface* tab : *model()) {
      if (tab->GetGroup() && std::ranges::contains(folders, *tab->GetGroup()) &&
          !std::ranges::contains(all, tab->GetHandle())) {
        all.push_back(tab->GetHandle());
      }
    }
  }
  return all;
}

std::vector<tab_groups::TabGroupId> WindowFolders::Lift(
    const std::vector<tab_groups::TabGroupId>& groups) {
  // While a folder is dragged, what's inside it may be before it.
  std::vector<tab_groups::TabGroupId> sorted;
  for (const tab_groups::TabGroupId& group : groups) {
    if (std::ranges::none_of(inside_, [&](const auto& folder) {
          return std::ranges::contains(groups, folder.first) &&
                 std::ranges::contains(folder.second, group);
        })) {
      sorted.push_back(group);
      if (const auto it = inside_.find(group); it != inside_.end()) {
        std::ranges::copy_if(it->second, std::back_inserter(sorted),
                             [&](const tab_groups::TabGroupId& inner) {
                               return std::ranges::contains(groups, inner);
                             });
      }
    }
  }

  std::optional<int> top;
  for (const tab_groups::TabGroupId& group : sorted) {
    const int level = GetAll()[group].level;
    if (!top || level < *top) {
      top = level;
    }
    SetLevel(group, level - *top);
  }
  return sorted;
}

void WindowFolders::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (change.type() == TabStripModelChange::kInserted) {
    // It may come from another window along with its folder.
    for (const auto& inserted : change.GetInsert()->contents) {
      if (inserted.tab->GetGroup()) {
        SaveInSession(inserted.tab, GetSessionValue(*inserted.tab->GetGroup()));
      }
      if (GetTabStripState(inserted.tab->GetHandle()) != TabStripState()) {
        SaveStripState(inserted.tab);
      }
    }
  } else if (change.type() == TabStripModelChange::kRemoved) {
    for (const auto& removed : change.GetRemove()->contents) {
      const tabs::TabHandle handle = removed.tab->GetHandle();
      restored_.erase(handle);
      left_folders_.erase(handle);
      if (tab_drag_ &&
          (tab_drag_->tab == handle || tab_drag_->partner == handle)) {
        tab_drag_.reset();
      }
    }
  }
  if (tab_strip_model->closing_all()) {
    return;
  }
  if (selection.active_tab_changed()) {
    // The one that's viewed is shown even if its folder is closed.
    for (tabs::TabInterface* tab : {selection.old_tab, selection.new_tab}) {
      tabs::TabInterface* const listed = tab && tab->GetBrowserWindowInterface()
                                             ? Glances::GetListedTab(tab)
                                             : nullptr;
      if (listed && listed->GetGroup()) {
        changed_.insert(*listed->GetGroup());
      }
    }
  }
  Update();
  if (change.type() != TabStripModelChange::kSelectionOnly) {
    TidySoon();
  }
}

void WindowFolders::OnTabGroupChanged(const TabGroupChange& change) {
  if (change.model->closing_all()) {
    return;
  }
  if (change.type == TabGroupChange::kClosed) {
    // What was inside is now a level further out.
    if (const auto it = inside_.find(change.group); it != inside_.end()) {
      const std::vector<tab_groups::TabGroupId> inside = std::move(it->second);
      inside_.erase(it);
      for (const tab_groups::TabGroupId& group : inside) {
        if (model()->group_model()->ContainsTabGroup(group)) {
          SetLevel(group, std::max(0, GetAll()[group].level - 1));
        }
      }
    }
    for (auto& [group, inside] : inside_) {
      std::erase(inside, change.group);
    }
    moved_.erase(change.group);
    changed_.erase(change.group);
    if (folder_drag_ && folder_drag_->group == change.group) {
      folder_drag_.reset();
    }
    if (change.GetCloseChange()->reason() ==
        TabGroupChange::TabGroupClosureReason::kGroupClosed) {
      GetAll().erase(change.group);
    }
  } else if (change.type == TabGroupChange::kMoved && !is_moving_ &&
             !folder_drag_) {
    moved_.insert(change.group);
  }
  // Closing goes through a state without the folder, but with its views.
  UpdateViewsSoon();
  TidySoon();
}

void WindowFolders::OnTabPinnedStateChanged(tabs::TabInterface* tab,
                                            int index) {
  Update();
  TidySoon();
}

void WindowFolders::TabGroupedStateChanged(
    TabStripModel* tab_strip_model,
    std::optional<tab_groups::TabGroupId> old_group,
    std::optional<tab_groups::TabGroupId> new_group,
    tabs::TabInterface* tab,
    int index) {
  // The tabs of a window that closes leave their folders, but the session has
  // to remember them.
  if (tab_strip_model->closing_all()) {
    return;
  }
  const tabs::TabHandle handle = tab->GetHandle();
  left_folders_.erase(handle);
  if (new_group) {
    if (const auto it = restored_.find(handle); it != restored_.end()) {
      const std::string value = std::move(it->second);
      restored_.erase(it);
      Restore(*new_group, value);
    }
    changed_.insert(*new_group);
  } else if (old_group) {
    left_folders_.emplace(handle, *old_group);
  }
  SaveInSession(tab, new_group ? GetSessionValue(*new_group) : std::string());
  Update();
  TidySoon();
}

void WindowFolders::OnSplitTabChanged(const SplitTabChange& change) {
  Update();
}

std::vector<WindowFolders::List> WindowFolders::GetLists() const {
  std::map<std::string, List> lists;
  for (tabs::TabInterface* tab : *model()) {
    const std::optional<tab_groups::TabGroupId> group = tab->GetGroup();
    if (tab->IsPinned() || Glances::GetBase(tab) ||
        (group && IsInsideDragged(*group))) {
      continue;
    }
    List& list = lists[TabSpaces::GetSessionData(
        tab->GetContents())[TabSpaces::kSpaceKey]];
    Item* const last = list.items.empty() ? nullptr : &list.items.back();
    if (last && ((group && last->group == group) ||
                 (!group && !last->group && tab->GetSplit() &&
                  last->tabs.back()->GetSplit() == tab->GetSplit()))) {
      last->tabs.push_back(tab);
      continue;
    }
    list.items.push_back({.group = group, .tabs = {tab}});
    FolderRow row;
    if (group) {
      const Folder* const folder = base::FindOrNull(GetAll(), *group);
      row.level = folder ? folder->level : 0;
      row.is_closed = model()->IsGroupCollapsed(*group);
    }
    list.rows.push_back(row);
  }

  std::vector<List> all;
  for (auto& [space, list] : lists) {
    all.push_back(std::move(list));
  }
  return all;
}

// static
std::optional<WindowFolders::Position> WindowFolders::Find(
    const std::vector<List>& lists,
    const tab_groups::TabGroupId& group) {
  for (const List& list : lists) {
    const auto it = std::ranges::find(list.items, group, &Item::group);
    if (it != list.items.end()) {
      return Position{&list, static_cast<size_t>(it - list.items.begin())};
    }
  }
  return std::nullopt;
}

// static
tabs::TabInterface* WindowFolders::GetLastTab(const List& list,
                                              size_t row,
                                              size_t first_skipped,
                                              size_t last_skipped) {
  std::vector<FolderRow> rows;
  std::vector<tabs::TabInterface*> last_tabs;
  size_t new_row = 0;
  for (size_t i = 0; i < list.items.size(); ++i) {
    if (i >= first_skipped && i <= last_skipped) {
      continue;
    }
    if (i == row) {
      new_row = rows.size();
    }
    rows.push_back(list.rows[i]);
    last_tabs.push_back(list.items[i].tabs.back());
  }
  return last_tabs[GetFolderEnd(rows, new_row) - 1];
}

bool WindowFolders::WasInsideBefore(const List& list,
                                    size_t row,
                                    const tab_groups::TabGroupId& group) const {
  while (row > 0 && list.items[row - 1].group) {
    --row;
    const auto it = inside_.find(*list.items[row].group);
    if (it != inside_.end() && std::ranges::contains(it->second, group)) {
      return true;
    }
  }
  return false;
}

void WindowFolders::Update() {
  if (model()->empty() || model()->closing_all()) {
    return;
  }
  const bool is_shown = IsShown();
  for (const List& list : GetLists()) {
    const std::vector<FolderPlace> places = GetFolderPlaces(list.rows);
    for (size_t row = 0; row < list.items.size(); ++row) {
      const std::optional<tab_groups::TabGroupId>& group =
          list.items[row].group;
      if (!group) {
        continue;
      }
      Look look;
      const FolderPlace& place = places[row];
      if (is_shown) {
        look.level = places[place.closed_by.value_or(row)].level;
        look.is_in_closed = place.closed_by.has_value();
      }
      const size_t end = is_shown ? GetFolderEnd(list.rows, row) : row + 1;
      for (size_t i = row; i < end; ++i) {
        look.tab_count += static_cast<int>(list.items[i].tabs.size());
      }
      UpdateLook(*group, look);
    }
  }
  if (folder_drag_) {
    const int level = GetLook(folder_drag_->group).level;
    for (const tab_groups::TabGroupId& group : folder_drag_->inside) {
      UpdateLook(group, {.level = level, .is_hidden = true});
    }
  }
  UpdateListedTabs(&browser_.get());
  if (!changed_.empty()) {
    UpdateViewsSoon();
  }
}

void WindowFolders::UpdateLook(const tab_groups::TabGroupId& group,
                               const Look& look) {
  Look& current = GetAll()[group].look;
  if (current != look) {
    current = look;
    changed_.insert(group);
  }
}

void WindowFolders::UpdateViewsSoon() {
  if (is_update_scheduled_) {
    return;
  }
  is_update_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&WindowFolders::UpdateViews, weak_factory_.GetWeakPtr()));
}

void WindowFolders::UpdateViews() {
  is_update_scheduled_ = false;
  if (model()->empty() || model()->closing_all()) {
    return;
  }
  Update();
  NotifyChanged(std::exchange(changed_, {}));
  is_update_scheduled_ = false;
}

void WindowFolders::Tidy() {
  is_tidy_scheduled_ = false;
  if (model()->empty() || model()->closing_all()) {
    return;
  }
  if (!IsTidyingAllowed()) {
    TidySoon(kRetryDelay);
    return;
  }
  const base::AutoReset<bool> moving(&is_moving_, true);
  for (const tab_groups::TabGroupId& group : std::exchange(moved_, {})) {
    const auto it = inside_.find(group);
    if (it != inside_.end() && !it->second.empty()) {
      const std::vector<tab_groups::TabGroupId> inside = it->second;
      BringInside(group, inside, GetAll()[group].level, /*is_shifted=*/true);
    }
  }
  if (TidyLooseTabs()) {
    TidySoon();
    return;
  }
  left_folders_.clear();
  TidyLevels();
  Update();
}

void WindowFolders::TidySoon(base::TimeDelta delay) {
  if (is_tidy_scheduled_) {
    return;
  }
  is_tidy_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&WindowFolders::Tidy, weak_factory_.GetWeakPtr()), delay);
}

bool WindowFolders::TidyLooseTabs() {
  for (const List& list : GetLists()) {
    for (size_t row = 1; row < list.items.size(); ++row) {
      if (!list.items[row].group || *list.rows[row].level == 0 ||
          list.items[row - 1].group) {
        continue;
      }
      size_t first = row - 1;
      while (first > 0 && !list.items[first - 1].group) {
        --first;
      }
      if (first > 0 && WasInsideBefore(list, first, *list.items[row].group)) {
        return TidyLooseTabs(list, first, row);
      }
    }
  }
  return false;
}

bool WindowFolders::TidyLooseTabs(const List& list,
                                  size_t first,
                                  size_t next_folder) {
  const std::vector<FolderPlace> places = GetFolderPlaces(list.rows);
  const std::vector<tabs::TabInterface*>& tabs = list.items[first].tabs;
  size_t folder = first - 1;

  // Under a closed folder, it's after everything that it hides.
  if (const size_t outermost = places[folder].closed_by.value_or(folder);
      list.rows[outermost].is_closed) {
    MoveAfter(tabs, GetLastTab(list, outermost, first, next_folder - 1));
    return true;
  }

  // Tabs that leave a folder go to the one that it's in.
  if (const auto left = left_folders_.find(tabs.front()->GetHandle());
      left != left_folders_.end()) {
    const auto it = std::ranges::find(list.items, left->second, &Item::group);
    const size_t row = it - list.items.begin();
    if (it != list.items.end() && row < first) {
      const std::optional<size_t> parent = GetFolderParent(list.rows, row);
      if (!parent) {
        MoveAfter(tabs, GetLastTab(list, row, first, next_folder - 1));
        return true;
      }
      folder = *parent;
    }
  }
  model()->AddToExistingGroup(GetIndices(tabs), *list.items[folder].group);
  return true;
}

void WindowFolders::TidyLevels() {
  for (const List& list : GetLists()) {
    std::vector<FolderRow> rows = list.rows;
    for (size_t row = 0; row < rows.size(); ++row) {
      const std::optional<tab_groups::TabGroupId>& group =
          list.items[row].group;
      if (!group) {
        continue;
      }
      int level = GetFolderPlaces(rows)[row].level;
      // A new folder doesn't take what was inside another one.
      if (!inside_.contains(*group) && row + 1 < rows.size() &&
          list.items[row + 1].group &&
          WasInsideBefore(list, row, *list.items[row + 1].group)) {
        level = FitFolderLevel(rows, row, level, /*depth=*/0);
      }
      rows[row].level = level;
      SetLevel(*group, level);
    }
  }

  inside_.clear();
  for (const List& list : GetLists()) {
    for (size_t row = 0; row < list.items.size(); ++row) {
      if (list.items[row].group) {
        std::vector<tab_groups::TabGroupId>& inside =
            inside_[*list.items[row].group];
        for (size_t i = row + 1; i < GetFolderEnd(list.rows, row); ++i) {
          inside.push_back(*list.items[i].group);
        }
      }
    }
  }
}

void WindowFolders::DragFolder(const tab_groups::TabGroupId& group, int x) {
  if (!folder_drag_ || folder_drag_->group != group) {
    FolderDrag drag = {
        .group = group, .start_level = GetAll()[group].level, .start_x = x};
    if (const auto it = inside_.find(group); it != inside_.end()) {
      drag.inside = it->second;
    }
    for (const tab_groups::TabGroupId& inner : drag.inside) {
      drag.depth =
          std::max(drag.depth, GetAll()[inner].level - drag.start_level);
    }
    folder_drag_ = std::move(drag);
  }
  const std::vector<List> lists = GetLists();
  const std::optional<Position> position = Find(lists, group);
  if (!position) {
    return;
  }
  const int wanted =
      folder_drag_->start_level +
      static_cast<int>(std::lround((x - folder_drag_->start_x) /
                                   static_cast<double>(kLevelDistance)));
  GetAll()[group].level = FitFolderLevel(position->list->rows, position->row,
                                         wanted, folder_drag_->depth);
  Update();
}

void WindowFolders::DragTab(tabs::TabInterface* tab, int x) {
  if (!tab_drag_ || tab_drag_->tab != tab->GetHandle()) {
    tab_drag_ = {.tab = tab->GetHandle(), .start_x = x};
  }
  tabs::TabHandle partner;
  if (x - tab_drag_->start_x >= kMakeFolderDistance && !tab->GetGroup() &&
      !tab->GetSplit() && !tab->IsPinned() &&
      model()->selection_model().size() == 1) {
    for (const List& list : GetLists()) {
      const auto it = std::ranges::find_if(list.items, [tab](const Item& item) {
        return item.tabs.front() == tab;
      });
      if (it != list.items.end() && it != list.items.begin() &&
          !std::prev(it)->group && std::prev(it)->tabs.size() == 1) {
        partner = std::prev(it)->tabs.front()->GetHandle();
      }
    }
  }
  if (tab_drag_->partner != partner) {
    tab_drag_->partner = partner;
    LayOutTab(&browser_.get(), tab);
  }
}

void WindowFolders::FinishDrag() {
  if (model()->empty() || model()->closing_all()) {
    return;
  }
  if (!model()->delegate()->IsTabStripEditable()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&WindowFolders::FinishDrag, weak_factory_.GetWeakPtr()),
        kRetryDelay);
    return;
  }

  if (const std::optional<FolderDrag> drag =
          std::exchange(folder_drag_, std::nullopt)) {
    const base::AutoReset<bool> moving(&is_moving_, true);
    BringInside(drag->group, drag->inside, drag->start_level,
                /*is_shifted=*/false);
    SaveInSession(drag->group);
    Update();
    TidySoon();
  }

  if (const std::optional<TabDrag> drag =
          std::exchange(tab_drag_, std::nullopt)) {
    tabs::TabInterface* const tab = drag->tab.Get();
    tabs::TabInterface* const partner = drag->partner.Get();
    if (tab && partner && !tab->GetGroup() && !partner->GetGroup() &&
        model()->GetIndexOfTab(tab) != TabStripModel::kNoTab &&
        model()->GetIndexOfTab(partner) != TabStripModel::kNoTab) {
      model()->OpenTabGroupEditor(
          model()->AddToNewGroup(GetIndices({partner, tab})));
    }
  }
}

void WindowFolders::BringInside(
    const tab_groups::TabGroupId& group,
    const std::vector<tab_groups::TabGroupId>& inside,
    int old_level,
    bool is_shifted) {
  if (!model()->group_model()->ContainsTabGroup(group)) {
    return;
  }
  std::vector<tab_groups::TabGroupId> followers;
  int depth = 0;
  for (const tab_groups::TabGroupId& inner : inside) {
    if (model()->group_model()->ContainsTabGroup(inner)) {
      followers.push_back(inner);
      depth = std::max(depth, GetAll()[inner].level - old_level);
    }
  }

  tabs::TabInterface* previous = nullptr;
  {
    // Where it is among the rest.
    const base::AutoReset<std::optional<FolderDrag>> without_inside(
        &folder_drag_, FolderDrag{.group = group, .inside = followers});
    const std::vector<List> lists = GetLists();
    const std::optional<Position> position = Find(lists, group);
    if (!position) {
      return;
    }
    const List& list = *position->list;
    const size_t row = position->row;
    const int start = model()->GetIndexOfTab(list.items[row].tabs.front());
    const std::optional<tab_groups::TabGroupId> before =
        start > 0 ? model()->GetTabGroupForTab(start - 1) : std::nullopt;
    if (is_shifted && before && std::ranges::contains(followers, *before) &&
        row + 1 < list.items.size()) {
      // Something that moves it one place further has put it among what's
      // inside, so it still has to go past what comes after that.
      previous = GetLastTab(list, row + 1, row, row);
    } else if (row > 0 && list.items[row - 1].group) {
      const FolderPlace place = GetFolderPlaces(list.rows)[row - 1];
      const size_t outermost = place.closed_by.value_or(row - 1);
      if (list.rows[outermost].is_closed) {
        previous = GetLastTab(list, outermost, row, row);
      }
    }
    if (row > 0 && !previous) {
      previous = list.items[row - 1].tabs.back();
    }
    const int level =
        FitFolderLevel(list.rows, row, GetAll()[group].level, depth);
    const int change = level - old_level;
    SetLevel(group, level);
    for (const tab_groups::TabGroupId& inner : followers) {
      SetLevel(inner, GetAll()[inner].level + change);
    }
  }

  if (previous) {
    MoveAfter(group, previous);
  }
  tab_groups::TabGroupId last = group;
  for (const tab_groups::TabGroupId& inner : followers) {
    const size_t end =
        model()->group_model()->GetTabGroup(last)->ListTabs().end();
    MoveAfter(inner, model()->GetTabAtIndex(static_cast<int>(end) - 1));
    last = inner;
  }
}

void WindowFolders::MoveAfter(const tab_groups::TabGroupId& group,
                              const tabs::TabInterface* tab) {
  const gfx::Range range =
      model()->group_model()->GetTabGroup(group)->ListTabs();
  const int start = static_cast<int>(range.start());
  const int target = model()->GetIndexOfTab(tab) + 1;
  if (start != target) {
    model()->MoveGroupTo(
        group,
        start > target ? target : target - static_cast<int>(range.length()));
  }
}

void WindowFolders::MoveAfter(
    const std::vector<tabs::TabInterface*>& loose_tabs,
    const tabs::TabInterface* tab) {
  tabs::TabInterface* const first = loose_tabs.front();
  const int start = model()->GetIndexOfTab(first);
  const int target = model()->GetIndexOfTab(tab) + 1;
  const int index =
      start > target ? target : target - static_cast<int>(loose_tabs.size());
  if (first->GetSplit()) {
    model()->MoveSplitTo(*first->GetSplit(), index, /*pinned=*/false,
                         std::nullopt);
  } else {
    model()->MoveWebContentsAt(start, index, /*select_after_move=*/false,
                               std::nullopt);
  }
}

std::vector<int> WindowFolders::GetIndices(
    const std::vector<tabs::TabInterface*>& tabs) const {
  std::vector<int> indices;
  for (const tabs::TabInterface* tab : tabs) {
    indices.push_back(model()->GetIndexOfTab(tab));
  }
  return indices;
}

void WindowFolders::SetLevel(const tab_groups::TabGroupId& group, int level) {
  Folder& folder = GetAll()[group];
  if (folder.level != level) {
    folder.level = level;
    SaveInSession(group);
  }
}

void WindowFolders::SaveInSession(const tab_groups::TabGroupId& group) {
  if (const TabGroup* const data = model()->group_model()->GetTabGroup(group)) {
    const gfx::Range range = data->ListTabs();
    for (size_t i = range.start(); i < range.end(); ++i) {
      SaveInSession(model()->GetTabAtIndex(static_cast<int>(i)),
                    GetSessionValue(group));
    }
  }
}

void WindowFolders::SaveInSession(tabs::TabInterface* tab,
                                  const std::string& value) {
  SaveInSession(tab, kSessionKey, value);
}

void WindowFolders::SaveInSession(tabs::TabInterface* tab,
                                  const std::string& key,
                                  const std::string& value) {
  SessionService* const session =
      SessionServiceFactory::GetForProfile(browser_->GetProfile());
  const SessionID tab_id =
      sessions::SessionTabHelper::IdForTab(tab->GetContents());
  if (session && tab_id.is_valid()) {
    session->AddTabExtraData(browser_->GetSessionID(), tab_id, key.c_str(),
                             value);
  }
}

void WindowFolders::ExpandActiveFolder() {
  const tabs::TabInterface* const active = model()->GetActiveTab();
  const std::optional<tab_groups::TabGroupId> group =
      active ? active->GetGroup() : std::nullopt;
  if (!group || !model()->IsGroupCollapsed(*group)) {
    return;
  }
  // The horizontal tabs can't show the active one while it's closed.
  const tab_groups::TabGroupVisualData look =
      *model()->group_model()->GetTabGroup(*group)->visual_data();
  model()->ChangeTabGroupVisuals(
      *group, tab_groups::TabGroupVisualData(look.title(), look.color(),
                                             /*is_collapsed=*/false));
}

bool WindowFolders::IsTidyingAllowed() const {
  return !folder_drag_ && !tab_drag_ &&
         model()->delegate()->IsTabStripEditable() &&
         !SessionRestore::IsRestoring(browser_->GetProfile());
}

TabStripModel* WindowFolders::model() const {
  return browser_->GetTabStripModel();
}

}  // namespace munkin
