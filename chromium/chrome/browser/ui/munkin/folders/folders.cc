// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/folders.h"

#include <utility>

#include "base/containers/map_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/glance/glances.h"
#include "chrome/browser/ui/munkin/strip/tab_strip_state.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

namespace {

using ChangedCallbacks =
    base::RepeatingCallbackList<void(const std::set<tab_groups::TabGroupId>&)>;

ChangedCallbacks& GetChangedCallbacks() {
  static base::NoDestructor<ChangedCallbacks> callbacks;
  return *callbacks;
}

// The ones of the windows that what's being dragged has gone through.
std::set<Folders*>& GetDragging() {
  static base::NoDestructor<std::set<Folders*>> dragging;
  return *dragging;
}

}  // namespace

DEFINE_USER_DATA(Folders);

Folders::~Folders() {
  GetDragging().erase(this);
}

// static
Folders::Look Folders::GetLook(const tab_groups::TabGroupId& group) {
  const Folder* const folder = base::FindOrNull(GetAll(), group);
  return folder ? folder->look : Look();
}

// static
std::string Folders::GetIcon(const tab_groups::TabGroupId& group) {
  const Folder* const folder = base::FindOrNull(GetAll(), group);
  return folder ? folder->icon : std::string();
}

// static
bool Folders::IsStrip(const tab_groups::TabGroupId& group) {
  const Folder* const folder = base::FindOrNull(GetAll(), group);
  return folder && folder->is_strip;
}

// static
base::CallbackListSubscription Folders::RegisterChanged(
    const tab_groups::TabGroupId& group,
    base::RepeatingClosure callback) {
  return GetChangedCallbacks().Add(base::BindRepeating(
      [](const tab_groups::TabGroupId& group,
         const base::RepeatingClosure& callback,
         const std::set<tab_groups::TabGroupId>& changed) {
        if (changed.contains(group)) {
          callback.Run();
        }
      },
      group, std::move(callback)));
}

// static
base::CallbackListSubscription Folders::RegisterAnyChanged(
    base::RepeatingClosure callback) {
  return GetChangedCallbacks().Add(
      base::IgnoreArgs<const std::set<tab_groups::TabGroupId>&>(
          std::move(callback)));
}

// static
std::vector<tabs::TabHandle> Folders::GetTabsOf(
    BrowserWindowInterface* browser,
    const tab_groups::TabGroupId& group) {
  const Folders* const folders = Get(browser->GetUnownedUserDataHost());
  return folders ? folders->ListTabs(group) : std::vector<tabs::TabHandle>();
}

// static
bool Folders::IsShownIn(const BrowserWindowInterface* browser) {
  const Folders* const folders =
      browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
  return folders && folders->IsShown();
}

// static
bool Folders::IsTabViewed(const tabs::TabInterface* tab) {
  const BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  if (!browser) {
    return false;
  }
  tabs::TabInterface* const active =
      browser->GetTabStripModel()->GetActiveTab();
  const tabs::TabInterface* const viewed =
      active ? Glances::GetListedTab(active) : nullptr;
  return viewed && (viewed == tab ||
                    (tab->GetSplit() && tab->GetSplit() == viewed->GetSplit()));
}

// static
bool Folders::IsInClosedFolder(const tabs::TabInterface* tab) {
  const std::optional<tab_groups::TabGroupId> group =
      tab ? tab->GetGroup() : std::nullopt;
  if (!group) {
    return false;
  }
  const BrowserWindowInterface* const browser =
      tab->GetBrowserWindowInterface();
  return GetLook(*group).is_in_closed ||
         (browser && browser->GetTabStripModel()->IsGroupCollapsed(*group));
}

// static
bool Folders::CanSleep(const tabs::TabInterface* tab) {
  const Folders* const folders = From(tab);
  return folders && folders->ShouldSleep(tab);
}

// static
bool Folders::IsAsleep(const tabs::TabInterface* tab) {
  return CanSleep(tab) && From(tab)->IsSleeping(tab);
}

// static
bool Folders::PutToSleep(const std::vector<tabs::TabHandle>& tabs) {
  Folders* const folders = tabs.empty() ? nullptr : From(tabs.front().Get());
  return folders && folders->Sleep(tabs);
}

// static
bool Folders::HandleBeforeUnloadFired(content::WebContents* contents,
                                      bool proceed,
                                      bool closing_window) {
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  Folders* const folders = From(tab);
  return folders && folders->OnBeforeUnloadFired(tab, proceed, closing_window);
}

// static
void Folders::OnDragged(const std::optional<tab_groups::TabGroupId>& group,
                        tabs::TabInterface* tab,
                        const gfx::Point& point_in_screen) {
  if (Folders* const folders = From(tab)) {
    GetDragging().insert(folders);
    folders->Drag(group, tab, point_in_screen);
  }
}

// static
void Folders::OnDragEnded(bool is_canceled) {
  for (Folders* folders : std::exchange(GetDragging(), {})) {
    folders->EndDrag(is_canceled);
  }
}

// static
int Folders::GetTabIndent(const tabs::TabInterface* tab) {
  const Folders* const folders = From(tab);
  return folders && folders->IsMakingFolder(tab) ? kIndent : 0;
}

// static
Folders::SessionData Folders::GetSessionData(content::WebContents* contents) {
  const tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  const std::string value = tab && tab->GetGroup()
                                ? GetSessionValue(*tab->GetGroup())
                                : std::string();
  SessionData data =
      value.empty() ? SessionData() : SessionData{{kSessionKey, value}};
  if (const std::string strip =
          tab ? GetTabStripSessionValue(tab->GetHandle()) : std::string();
      !strip.empty()) {
    data[kTabStripSessionKey] = strip;
  }
  return data;
}

// static
void Folders::RestoreTab(tabs::TabInterface* tab, const SessionData& data) {
  if (const std::string* const strip =
          base::FindOrNull(data, std::string(kTabStripSessionKey))) {
    SetTabStripState(tab->GetHandle(), ParseTabStripSessionValue(*strip));
    if (Folders* const folders = From(tab)) {
      folders->SaveStripState(tab);
    }
  }
  const std::string* const value =
      base::FindOrNull(data, std::string(kSessionKey));
  Folders* const folders = From(tab);
  if (folders && value && !value->empty()) {
    folders->Restore(tab, *value);
  }
}

// static
void Folders::RestoreFolder(BrowserWindowInterface* browser,
                            const tab_groups::TabGroupId& group,
                            const SessionData& data) {
  const std::string* const value =
      base::FindOrNull(data, std::string(kSessionKey));
  Folders* const folders = Get(browser->GetUnownedUserDataHost());
  if (folders && value && !value->empty()) {
    folders->Restore(group, *value);
  }
}

// static
std::vector<tabs::TabHandle> Folders::WithSubfolders(
    BrowserWindowInterface* browser,
    const std::vector<tabs::TabHandle>& tabs) {
  const Folders* const folders = Get(browser->GetUnownedUserDataHost());
  return folders ? folders->AddSubfolders(tabs) : tabs;
}

// static
std::vector<tab_groups::TabGroupId> Folders::MoveToTop(
    BrowserWindowInterface* browser,
    const std::vector<tab_groups::TabGroupId>& groups) {
  Folders* const folders = Get(browser->GetUnownedUserDataHost());
  return folders ? folders->Lift(groups) : groups;
}

// static
std::map<tab_groups::TabGroupId, Folders::Folder>& Folders::GetAll() {
  static base::NoDestructor<std::map<tab_groups::TabGroupId, Folder>> folders;
  return *folders;
}

// static
std::string Folders::GetSessionValue(const tab_groups::TabGroupId& group) {
  const Folder* const folder = base::FindOrNull(GetAll(), group);
  return folder && (folder->level > 0 || !folder->icon.empty() ||
                    folder->is_strip)
             ? base::StrCat({base::NumberToString(folder->level), "|",
                             folder->icon, folder->is_strip ? "|strip" : ""})
             : std::string();
}

// static
void Folders::NotifyChanged(const std::set<tab_groups::TabGroupId>& groups) {
  GetChangedCallbacks().Notify(groups);
}

// static
Folders* Folders::From(const tabs::TabInterface* tab) {
  // Tabs that are between windows, like the ones being dragged, have none.
  const BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  return browser ? Get(const_cast<BrowserWindowInterface*>(browser)
                           ->GetUnownedUserDataHost())
                 : nullptr;
}

}  // namespace munkin
