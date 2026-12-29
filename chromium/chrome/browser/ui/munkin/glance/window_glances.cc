// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/glance/window_glances.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/containers/map_util.h"
#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/glance/glance_prefs.h"
#include "chrome/browser/ui/munkin/spaces/listed_tabs.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/tabs/public/split_tab_data.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "ui/aura/env.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/page_transition_types.h"
#include "url/origin.h"

namespace munkin {

namespace {

using ui::mojom::WindowOpenDisposition;

// How long to wait for a button or a drag.
constexpr base::TimeDelta kReturnRetryDelay = base::Milliseconds(30);

}  // namespace

WindowGlances::WindowGlances(BrowserWindowInterface* browser)
    : browser_(*browser),
      scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {
  model()->AddObserver(this);
}

WindowGlances::~WindowGlances() = default;

tabs::TabInterface* WindowGlances::GetShownGlance() const {
  tabs::TabInterface* const active = model()->GetActiveTab();
  return active && !active->IsSplit() && GetBase(active) ? active : nullptr;
}

void WindowGlances::Close() {
  if (tabs::TabInterface* const glance = GetShownGlance()) {
    model()->CloseWebContentsAt(model()->GetIndexOfTab(glance),
                                TabCloseTypes::CLOSE_USER_GESTURE |
                                    TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
  }
}

void WindowGlances::Release(Place place) {
  tabs::TabInterface* const glance = GetShownGlance();
  if (!glance) {
    return;
  }
  tabs::TabInterface* const base = GetBase(glance);
  {
    // The base gives its page back to the window before it can go beside it.
    const base::AutoReset<bool> keep_base(&is_keeping_base_, true);
    model()->ActivateTab(base);
  }
  Forget(glance->GetHandle());

  // Its place is after the base.
  tabs::TabInterface* const last =
      base->IsSplit()
          ? model()->GetSplitData(*base->GetSplit())->ListTabs().back()
          : base;
  const int index = model()->GetIndexOfTab(glance);
  const int last_index = model()->GetIndexOfTab(last);
  if (base->IsPinned()) {
    model()->MoveWebContentsAt(index, model()->IndexOfFirstNonPinnedTab(),
                               /*select_after_move=*/false, std::nullopt);
  } else {
    model()->MoveWebContentsAt(index,
                               index > last_index ? last_index + 1 : last_index,
                               /*select_after_move=*/false, base->GetGroup());
  }

  if (place == Place::kBesideBase && !base->IsSplit()) {
    model()->AddToNewSplit({model()->GetIndexOfTab(glance)},
                           split_tabs::SplitTabVisualData(),
                           split_tabs::SplitTabCreatedSource::kLinkClick);
  }
  model()->ActivateTab(glance);
  UpdateTabStrip();
}

GURL WindowGlances::GetHoveredLink(content::WebContents* contents) const {
  return contents == hovered_contents_.get() ? hovered_link_ : GURL();
}

content::WebContents* WindowGlances::GetHoveredContents() const {
  return hovered_contents_.get();
}

void WindowGlances::OpenLink(content::WebContents* contents, const GURL& url) {
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  if (!tab) {
    return;
  }
  content::RenderFrameHost* const page = contents->GetPrimaryMainFrame();
  // It doesn't say where it comes from, because only the renderer knows what
  // the page wants to tell.
  content::OpenURLParams params(url, content::Referrer(),
                                WindowOpenDisposition::kCurrentTab,
                                ui::PAGE_TRANSITION_LINK,
                                /*is_renderer_initiated=*/false);
  params.initiator_origin = page->GetLastCommittedOrigin();
  params.source_site_instance = page->GetSiteInstance();
  params.user_gesture = true;
  if (GetBase(tab)) {
    contents->OpenURL(params, /*navigation_handle_callback=*/{});
  } else {
    OpenFrom(tab, std::move(params));
  }
}

base::WeakPtr<WindowGlances> WindowGlances::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

base::CallbackListSubscription WindowGlances::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

bool WindowGlances::IsEnabled() const {
  return prefs().GetBoolean(kGlancePref);
}

tabs::TabHandle WindowGlances::FindBase(tabs::TabHandle tab) const {
  const tabs::TabHandle* const base = base::FindOrNull(bases_, tab);
  return base ? *base : tabs::TabHandle::Null();
}

tabs::TabHandle WindowGlances::FindGlance(tabs::TabHandle tab) const {
  const auto it = std::ranges::find(
      bases_, tab, [](const auto& entry) { return entry.second; });
  return it == bases_.end() ? tabs::TabHandle::Null() : it->first;
}

bool WindowGlances::IsKeepingBase() const {
  return is_keeping_base_;
}

void WindowGlances::OpenFrom(tabs::TabInterface* tab,
                             content::OpenURLParams params) {
  if (GetGlance(tab)) {
    CloseGlanceOf(tab);
  }
  const base::AutoReset<std::optional<tabs::TabHandle>> opening(
      &opening_from_, tab->GetHandle());
  params.disposition = WindowOpenDisposition::kNewForegroundTab;
  tab->GetContents()->OpenURL(params, /*navigation_handle_callback=*/{});
}

tabs::TabHandle WindowGlances::ClaimNewTab(NavigateParams* params) {
  const tabs::TabHandle base =
      opening_from_ ? *opening_from_ : GetPinToCover(*params);
  if (params->disposition != WindowOpenDisposition::kNewForegroundTab ||
      model()->GetIndexOfTab(base.Get()) == TabStripModel::kNoTab ||
      GetGlance(base.Get())) {
    return tabs::TabHandle::Null();
  }
  // It isn't in the group of its base, which would keep it with its tabs.
  params->tabstrip_index = model()->count();
  params->tabstrip_add_types |= AddTabTypes::ADD_FORCE_INDEX;
  params->tabstrip_add_types &= ~AddTabTypes::ADD_PINNED;
  params->group.reset();
  return base;
}

void WindowGlances::AddGlance(tabs::TabHandle tab, tabs::TabHandle base) {
  bases_[tab] = base;
}

void WindowGlances::CloseGlanceOf(tabs::TabInterface* base) {
  tabs::TabInterface* const glance = GetGlance(base);
  if (!glance) {
    return;
  }
  if (glance->IsActivated()) {
    const base::AutoReset<bool> keep_base(&is_keeping_base_, true);
    model()->ActivateTab(base);
  }
  model()->CloseWebContentsAt(model()->GetIndexOfTab(glance),
                              TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
}

void WindowGlances::OnLinkHovered(content::WebContents* contents,
                                  const GURL& url) {
  // Leaving a page doesn't tell anything about the links of another one, which
  // only says when the link under the mouse changes.
  if (url.is_empty() && contents != hovered_contents_.get()) {
    return;
  }
  hovered_contents_ = contents->GetWeakPtr();
  hovered_link_ = url;
}

void WindowGlances::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  bool update_tab_strip = false;
  if (change.type() == TabStripModelChange::kInserted) {
    for (const auto& inserted : change.GetInsert()->contents) {
      if (GetBase(inserted.tab)) {
        SaveInSession(inserted.tab,
                      GetSessionData(inserted.contents)[kSessionKey]);
        update_tab_strip = true;
      }
    }
  } else if (change.type() == TabStripModelChange::kRemoved) {
    for (const auto& removed : change.GetRemove()->contents) {
      const tabs::TabHandle handle = removed.tab->GetHandle();
      if (bases_.erase(handle)) {
        continue;
      }
      const tabs::TabHandle glance = FindGlance(handle);
      if (glance == tabs::TabHandle::Null()) {
        continue;
      }
      // The model can't change until it has told everyone about this.
      if (TabRemoveReasonUtils::WillDeleteTab(removed.remove_reason) &&
          !tab_strip_model->closing_all()) {
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(
                           [](tabs::TabHandle handle) {
                             if (tabs::TabInterface* const tab = handle.Get()) {
                               tab->Close();
                             }
                           },
                           glance));
      }
      Forget(glance);
    }
  }

  if (tab_strip_model->closing_all()) {
    return;
  }
  if (selection.active_tab_changed() && !is_keeping_base_ &&
      selection.new_tab && GetGlance(selection.new_tab)) {
    ReturnToGlanceSoon();
  }
  if (update_tab_strip) {
    UpdateTabStrip();
  }
}

void WindowGlances::OnTabPinnedStateChanged(tabs::TabInterface* tab,
                                            int index) {
  if (tab->IsPinned()) {
    Forget(tab->GetHandle());
  }
}

void WindowGlances::TabGroupedStateChanged(
    TabStripModel* tab_strip_model,
    std::optional<tab_groups::TabGroupId> old_group,
    std::optional<tab_groups::TabGroupId> new_group,
    tabs::TabInterface* tab,
    int index) {
  if (new_group) {
    Forget(tab->GetHandle());
  }
}

void WindowGlances::OnSplitTabChanged(const SplitTabChange& change) {
  if (change.type == SplitTabChange::Type::kAdded ||
      change.type == SplitTabChange::Type::kContentsChanged) {
    for (const tabs::TabInterface* tab :
         model()->GetSplitData(change.split_id)->ListTabs()) {
      Forget(tab->GetHandle());
    }
  }
}

tabs::TabHandle WindowGlances::GetPinToCover(
    const NavigateParams& params) const {
  const tabs::TabInterface* const tab =
      params.source_contents
          ? tabs::TabInterface::MaybeGetFromContents(params.source_contents)
          : nullptr;
  // What doesn't come from the page isn't one of its links, and who has chosen
  // the container wants a tab.
  if (!tab || !tab->IsPinned() || !tab->IsActivated() ||
      !prefs().GetBoolean(kGlanceForPinsPref) || !params.user_gesture ||
      !(params.source_site_instance || params.contents_to_insert) ||
      params.storage_partition_config || !params.url.SchemeIsHTTPOrHTTPS() ||
      !ui::PageTransitionCoreTypeIs(params.transition,
                                    ui::PAGE_TRANSITION_LINK) ||
      url::Origin::Create(params.url)
          .IsSameOriginWith(params.source_contents->GetLastCommittedURL()) ||
      TabSpaces::HasSpaceForPage(&browser_.get(), params.url)) {
    return tabs::TabHandle::Null();
  }
  return tab->GetHandle();
}

void WindowGlances::Forget(tabs::TabHandle tab) {
  if (!bases_.erase(tab)) {
    return;
  }
  if (tab.Get()) {
    SaveInSession(tab.Get(), std::string());
  }
  changed_callbacks_.Notify();
  UpdateTabStrip();
}

void WindowGlances::ReturnToGlance() {
  tabs::TabInterface* const active = model()->GetActiveTab();
  tabs::TabInterface* const glance = active ? GetGlance(active) : nullptr;
  if (!glance) {
    return;
  }
  if (aura::Env::GetInstance()->IsMouseButtonDown() ||
      !model()->delegate()->IsTabStripEditable()) {
    ReturnToGlanceSoon(kReturnRetryDelay);
    return;
  }
  model()->ActivateTab(glance);
}

void WindowGlances::ReturnToGlanceSoon(base::TimeDelta delay) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(&WindowGlances::ReturnToGlance, GetWeakPtr()),
      delay);
}

void WindowGlances::UpdateTabStrip() {
  if (model()->closing_all()) {
    return;
  }
  UpdateListedTabs(&browser_.get());
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<WindowGlances> glances) {
                       if (glances && !glances->model()->closing_all()) {
                         UpdateListedTabs(&glances->browser_.get());
                         LayOutListedTabs(&glances->browser_.get());
                       }
                     },
                     GetWeakPtr()));
}

void WindowGlances::SaveInSession(tabs::TabInterface* tab,
                                  const std::string& value) {
  SessionService* const session =
      SessionServiceFactory::GetForProfile(browser_->GetProfile());
  const SessionID tab_id =
      sessions::SessionTabHelper::IdForTab(tab->GetContents());
  if (session && tab_id.is_valid()) {
    session->AddTabExtraData(browser_->GetSessionID(), tab_id, kSessionKey,
                             value);
  }
}

const PrefService& WindowGlances::prefs() const {
  return *browser_->GetProfile()->GetPrefs();
}

TabStripModel* WindowGlances::model() const {
  return browser_->GetTabStripModel();
}

}  // namespace munkin
