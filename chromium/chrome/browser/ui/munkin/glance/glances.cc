// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/glance/glances.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/session_types.h"
#include "components/tabs/public/split_tab_data.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "url/gurl.h"

namespace munkin {

namespace {

using ui::mojom::WindowOpenDisposition;

}  // namespace

DEFINE_USER_DATA(Glances);

// static
tabs::TabInterface* Glances::GetBase(const tabs::TabInterface* tab) {
  const Glances* const glances = From(tab);
  return glances ? glances->FindBase(tab->GetHandle()).Get() : nullptr;
}

// static
tabs::TabInterface* Glances::GetGlance(const tabs::TabInterface* tab) {
  const Glances* const glances = From(tab);
  return glances ? glances->FindGlance(tab->GetHandle()).Get() : nullptr;
}

// static
tabs::TabInterface* Glances::GetListedTab(tabs::TabInterface* tab) {
  tabs::TabInterface* const base = GetBase(tab);
  return base ? base : tab;
}

// static
int Glances::GetListedIndex(const TabStripModel* model, int index) {
  tabs::TabInterface* const base = model->ContainsIndex(index)
                                       ? GetBase(model->GetTabAtIndex(index))
                                       : nullptr;
  const int base_index =
      base ? model->GetIndexOfTab(base) : TabStripModel::kNoTab;
  return base_index == TabStripModel::kNoTab ? index : base_index;
}

// static
void Glances::AddListedTabs(std::set<tabs::TabInterface*>& tabs) {
  std::set<tabs::TabInterface*> listed;
  for (tabs::TabInterface* tab : tabs) {
    tabs::TabInterface* const base = GetBase(tab);
    if (!base) {
      continue;
    }
    listed.insert(base);
    if (base->IsSplit()) {
      const std::vector<tabs::TabInterface*> split =
          base->GetBrowserWindowInterface()
              ->GetTabStripModel()
              ->GetSplitData(*base->GetSplit())
              ->ListTabs();
      listed.insert(split.begin(), split.end());
    }
  }
  tabs.merge(listed);
}

// static
tabs::TabInterface* Glances::GetTabToActivate(tabs::TabInterface* tab,
                                              bool is_pressed) {
  const Glances* const glances = From(tab);
  tabs::TabInterface* const glance =
      glances && !is_pressed && !glances->IsKeepingBase() ? GetGlance(tab)
                                                          : nullptr;
  return glance ? glance : tab;
}

// static
bool Glances::CanOpen(content::WebContents* source, const GURL& url) {
  const tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(source);
  const Glances* const glances = From(tab);
  return glances && glances->IsEnabled() && url.SchemeIsHTTPOrHTTPS() &&
         !GetBase(tab);
}

// static
void Glances::Open(content::WebContents* source,
                   content::OpenURLParams params) {
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(source);
  if (Glances* const glances = From(tab)) {
    glances->OpenFrom(tab, std::move(params));
  }
}

// static
bool Glances::OpenInPlace(NavigateParams params) {
  if (!params.source_contents || !params.user_gesture ||
      params.disposition != WindowOpenDisposition::kNewForegroundTab ||
      !params.url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(params.source_contents);
  if (!GetBase(tab) ||
      From(tab)->GetHoveredLink(params.source_contents) != params.url) {
    return false;
  }
  content::OpenURLParams open_params(
      params.url, params.referrer, WindowOpenDisposition::kCurrentTab,
      ui::PAGE_TRANSITION_LINK, /*is_renderer_initiated=*/true);
  open_params.initiator_origin = params.initiator_origin;
  open_params.source_site_instance = params.source_site_instance;
  open_params.user_gesture = true;
  // The page is still waiting for an answer.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<content::WebContents> contents,
             const content::OpenURLParams& params) {
            if (contents) {
              contents->OpenURL(params, /*navigation_handle_callback=*/{});
            }
          },
          params.source_contents->GetWeakPtr(), std::move(open_params)));
  return true;
}

// static
tabs::TabHandle Glances::Claim(BrowserWindowInterface* browser,
                               NavigateParams* params) {
  Glances* const glances = Get(browser->GetUnownedUserDataHost());
  return glances ? glances->ClaimNewTab(params) : tabs::TabHandle::Null();
}

// static
void Glances::Add(BrowserWindowInterface* browser,
                  tabs::TabHandle tab,
                  tabs::TabHandle base) {
  Get(browser->GetUnownedUserDataHost())->AddGlance(tab, base);
}

// static
bool Glances::HandleUserClosingTabs(BrowserWindowInterface* browser,
                                    const std::vector<tabs::TabHandle>& tabs) {
  Glances* const glances = Get(browser->GetUnownedUserDataHost());
  if (!glances || tabs.empty()) {
    return false;
  }
  if (std::ranges::all_of(
          tabs, [](tabs::TabHandle tab) { return GetBase(tab.Get()); })) {
    return true;
  }
  for (const tabs::TabHandle handle : tabs) {
    tabs::TabInterface* const tab = handle.Get();
    const tabs::TabInterface* const glance = GetGlance(tab);
    if (glance && !std::ranges::contains(tabs, glance->GetHandle())) {
      glances->CloseGlanceOf(tab);
    }
  }
  return false;
}

// static
void Glances::SetHoveredLink(content::WebContents* contents, const GURL& url) {
  if (Glances* const glances =
          From(tabs::TabInterface::MaybeGetFromContents(contents))) {
    glances->OnLinkHovered(contents, url);
  }
}

// static
Glances::SessionData Glances::GetSessionData(content::WebContents* contents) {
  const tabs::TabInterface* const base =
      GetBase(tabs::TabInterface::MaybeGetFromContents(contents));
  return base ? SessionData{{kSessionKey,
                             base::NumberToString(
                                 sessions::SessionTabHelper::IdForTab(
                                     base->GetContents())
                                     .id())}}
              : SessionData();
}

// static
void Glances::DropFromSession(
    std::vector<std::unique_ptr<sessions::SessionWindow>>& windows) {
  for (const std::unique_ptr<sessions::SessionWindow>& window : windows) {
    const auto get_base = [](const std::unique_ptr<sessions::SessionTab>& tab) {
      const auto it = tab->extra_data.find(kSessionKey);
      return it == tab->extra_data.end() ? std::string() : it->second;
    };
    const auto find = [&window](const std::string& id) {
      return std::ranges::find_if(window->tabs, [&id](const auto& tab) {
        return base::NumberToString(tab->tab_id.id()) == id;
      });
    };
    std::string selected;
    if (window->selected_tab_index >= 0 &&
        window->selected_tab_index < static_cast<int>(window->tabs.size())) {
      const auto& tab = window->tabs[window->selected_tab_index];
      const std::string base = get_base(tab);
      selected = base.empty() ? base::NumberToString(tab->tab_id.id()) : base;
    }
    // One whose base is gone is all that's left of it.
    const size_t count = window->tabs.size();
    std::set<std::string> bases;
    for (const auto& tab : window->tabs) {
      if (get_base(tab).empty()) {
        bases.insert(base::NumberToString(tab->tab_id.id()));
      }
    }
    std::erase_if(window->tabs, [&](const auto& tab) {
      return bases.contains(get_base(tab));
    });
    if (window->tabs.size() != count) {
      if (const auto it = find(selected); it != window->tabs.end()) {
        window->selected_tab_index =
            static_cast<int>(it - window->tabs.begin());
      }
    }
  }
}

// static
Glances* Glances::From(const tabs::TabInterface* tab) {
  // Tabs that are between windows, like the ones being dragged, have none.
  const BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  return browser ? Get(const_cast<BrowserWindowInterface*>(browser)
                           ->GetUnownedUserDataHost())
                 : nullptr;
}

}  // namespace munkin
