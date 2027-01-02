// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"

#include <utility>

#include "base/containers/map_util.h"
#include "base/values.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/munkin/glance/glances.h"
#include "chrome/browser/ui/munkin/spaces/site_rules.h"
#include "chrome/browser/ui/munkin/start/start_tab.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/grit/generated_resources.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/menus/simple_menu_model.h"

namespace munkin {

namespace {

class RestoredTab : public content::WebContentsUserData<RestoredTab> {
 public:
  ~RestoredTab() override = default;

  const TabSpaces::SessionData& data() const { return data_; }

 private:
  friend class content::WebContentsUserData<RestoredTab>;

  RestoredTab(content::WebContents* contents, TabSpaces::SessionData data)
      : content::WebContentsUserData<RestoredTab>(*contents),
        data_(std::move(data)) {}

  const TabSpaces::SessionData data_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(RestoredTab);

tabs::TabHandle GetHandle(content::WebContents* contents) {
  const tabs::TabInterface* const tab =
      contents ? tabs::TabInterface::MaybeGetFromContents(contents) : nullptr;
  return tab ? tab->GetHandle() : tabs::TabHandle::Null();
}

}  // namespace

DEFINE_USER_DATA(TabSpaces);

// static
bool TabSpaces::IsTabHidden(const tabs::TabInterface* tab) {
  const TabSpaces* const spaces = From(tab);
  return Glances::GetBase(tab) || IsStartTab(tab) ||
         (spaces && spaces->IsHidden(tab));
}

// static
std::string TabSpaces::GetSpace(const tabs::TabInterface* tab) {
  const TabSpaces* const spaces = From(tab);
  if (!spaces) {
    return std::string();
  }
  const SessionData data = spaces->GetData(tab);
  const std::string* const space =
      base::FindOrNull(data, std::string(kSpaceKey));
  return space && (!tab->IsPinned() || data.contains(kPinnedInSpaceKey))
             ? *space
             : std::string();
}

// static
int TabSpaces::SkipHiddenTabs(const TabStripModel* model, int index, int step) {
  while (model->ContainsIndex(index) &&
         IsTabHidden(model->GetTabAtIndex(index))) {
    index += step;
  }
  return index;
}

// static
void TabSpaces::RunCommand(BrowserWindowInterface* browser, int command_id) {
  if (TabSpaces* const spaces = Get(browser->GetUnownedUserDataHost())) {
    spaces->Run(command_id);
  }
}

// static
std::unique_ptr<ui::SimpleMenuModel> TabSpaces::CreateMoveMenu(
    const std::vector<tabs::TabHandle>& tabs) {
  TabSpaces* const spaces = From(tabs);
  return spaces ? spaces->CreateMenuToMove(tabs) : nullptr;
}

// static
std::optional<int> TabSpaces::GetPinInSpaceLabel(
    const std::vector<tabs::TabHandle>& tabs) {
  const TabSpaces* const spaces = From(tabs);
  return spaces ? spaces->GetPinLabel(tabs) : std::nullopt;
}

// static
bool TabSpaces::TogglePinnedInSpace(const std::vector<tabs::TabHandle>& tabs) {
  TabSpaces* const spaces = From(tabs);
  return spaces && spaces->TogglePins(tabs);
}

// static
std::optional<content::StoragePartitionConfig> TabSpaces::GetNewTabPartition(
    BrowserWindowInterface* browser) {
  const TabSpaces* const spaces =
      browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
  return spaces ? spaces->GetPartition() : std::nullopt;
}

// static
bool TabSpaces::HasSpaceForPage(BrowserWindowInterface* browser,
                                const GURL& url) {
  const TabSpaces* const spaces = Get(browser->GetUnownedUserDataHost());
  return spaces && spaces->HasSpace(url);
}

// static
bool TabSpaces::LeavesNewTab(BrowserWindowInterface* browser, const GURL& url) {
  const TabSpaces* const spaces = Get(browser->GetUnownedUserDataHost());
  return spaces && spaces->LeavesNewTabFor(url);
}

// static
base::ScopedClosureRunner TabSpaces::RouteNewTab(
    BrowserWindowInterface* browser,
    NavigateParams* params) {
  TabSpaces* const spaces = Get(browser->GetUnownedUserDataHost());
  return spaces ? spaces->Route(params) : base::ScopedClosureRunner();
}

// static
bool TabSpaces::OpenInOtherContainer(NavigateParams params) {
  TabSpaces* const spaces = From({GetHandle(params.source_contents)});
  return spaces && spaces->OpenElsewhere(std::move(params));
}

// static
std::unique_ptr<ui::SimpleMenuModel> TabSpaces::CreateSiteMenu(
    const std::vector<tabs::TabHandle>& tabs) {
  TabSpaces* const spaces = From(tabs);
  const std::string site =
      spaces ? spaces->GetSiteForMenu(tabs) : std::string();
  return site.empty() ? nullptr : spaces->CreateMenuForSite(site);
}

// static
std::u16string TabSpaces::GetSiteMenuLabel(
    const std::vector<tabs::TabHandle>& tabs) {
  const TabSpaces* const spaces = From(tabs);
  return l10n_util::GetStringFUTF16(
      IDS_MUNKIN_SPACES_ALWAYS_OPEN_IN,
      GetSiteForDisplay(spaces ? spaces->GetSiteForMenu(tabs) : std::string()));
}

// static
void TabSpaces::ShowTab(BrowserWindowInterface* browser,
                        const base::Value& tab) {
  TabStripModel* const model = browser->GetTabStripModel();
  const int index = model->GetIndexOfTab(tabs::TabHandle(tab.GetInt()).Get());
  if (index != TabStripModel::kNoTab) {
    model->ActivateTabAt(index);
  }
}

// static
TabSpaces::SessionData TabSpaces::GetSessionData(
    content::WebContents* contents) {
  const tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  const TabSpaces* const spaces = From(tab);
  SessionData data = spaces ? spaces->GetData(tab) : SessionData();
  data.merge(Folders::GetSessionData(contents));
  return data;
}

// static
void TabSpaces::StashSessionData(content::WebContents* contents,
                                 const SessionData& extra_data) {
  if (extra_data.contains(kSpaceKey)) {
    RestoredTab::CreateForWebContents(contents, extra_data);
  }
}

// static
TabSpaces::SessionData TabSpaces::TakeSessionData(
    content::WebContents* contents) {
  const RestoredTab* const tab = RestoredTab::FromWebContents(contents);
  const SessionData data = tab ? tab->data() : SessionData();
  contents->RemoveUserData(RestoredTab::UserDataKey());
  return data;
}

// static
void TabSpaces::RestoreGroup(BrowserWindowInterface* browser,
                             const std::optional<tab_groups::TabGroupId>& group,
                             const SessionData& extra_data) {
  TabSpaces* const spaces = Get(browser->GetUnownedUserDataHost());
  const std::string* const id =
      base::FindOrNull(extra_data, std::string(kSpaceKey));
  if (!group) {
    return;
  }
  Folders::RestoreFolder(browser, *group, extra_data);
  if (!spaces || !id) {
    return;
  }
  std::vector<tabs::TabHandle> tabs;
  for (tabs::TabInterface* tab : *browser->GetTabStripModel()) {
    if (tab->GetGroup() == group) {
      tabs.push_back(tab->GetHandle());
    }
  }
  spaces->MoveTabsTo(*id, tabs);
}

// static
const TabSpaces* TabSpaces::From(const tabs::TabInterface* tab) {
  // Tabs that are between windows, like the ones being dragged, have none.
  const BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  return browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
}

// static
TabSpaces* TabSpaces::From(const std::vector<tabs::TabHandle>& tabs) {
  tabs::TabInterface* const tab = tabs.empty() ? nullptr : tabs.front().Get();
  BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  return browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
}

}  // namespace munkin
