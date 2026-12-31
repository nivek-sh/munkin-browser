// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/given_tab.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/munkin/agents/given_tab_mark.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "content/public/browser/invalidate_type.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "net/base/url_util.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace munkin {

namespace {

// Returns what the tab shows while an agent has `taken`. For the person, the
// tab is still at the same address, which is also where it opens if the browser
// closes before it's back.
std::unique_ptr<content::WebContents> CreateStandIn(
    content::WebContents* taken,
    const std::u16string& holder) {
  Profile* const profile =
      Profile::FromBrowserContext(taken->GetBrowserContext());
  // With the same sessions, because the container of the tab depends on it.
  const content::StoragePartitionConfig partition =
      taken->GetPrimaryMainFrame()->GetStoragePartition()->GetConfig();
  content::WebContents::CreateParams params(
      profile, partition.is_default()
                   ? content::SiteInstance::Create(profile)
                   : content::SiteInstance::CreateForFixedStoragePartition(
                         profile, GURL(), partition));
  params.initially_hidden =
      taken->GetVisibility() != content::Visibility::VISIBLE;
  std::unique_ptr<content::WebContents> contents =
      content::WebContents::Create(params);
  MarkAsGivenTab(contents.get(), holder);
  return contents;
}

void LoadStandIn(content::WebContents* contents,
                 const GURL& url,
                 const std::u16string& title) {
  content::NavigationController& controller = contents->GetController();
  controller.LoadURLWithParams(
      content::NavigationController::LoadURLParams(net::AppendQueryParameter(
          GURL(base::StrCat({content::kChromeUIScheme, "://", kGivenTabHost})),
          kGivenTabUrlParameter, url.spec())));
  if (content::NavigationEntry* const entry = controller.GetPendingEntry()) {
    entry->SetVirtualURL(url);
    entry->SetTitle(title);
    // The tab is already there, and it could take a while to load.
    contents->NotifyNavigationStateChanged(content::INVALIDATE_TYPE_ALL);
  }
}

}  // namespace

GivenTab::GivenTab(Delegate* delegate, std::string page)
    : delegate_(*delegate), page_(std::move(page)) {}

GivenTab::~GivenTab() = default;

// static
bool GivenTab::CanTake(tabs::TabInterface* tab) {
  content::WebContents* const contents = tab->GetContents();
  return contents->GetLastCommittedURL().SchemeIsHTTPOrHTTPS() &&
         !contents->IsCrashed() && GetGivenTabHolder(contents).empty() &&
         !DevToolsWindow::GetInstanceForInspectedWebContents(contents) &&
         tab->CanShowModalUI();
}

std::unique_ptr<content::WebContents> GivenTab::Take(
    tabs::TabInterface* tab,
    const std::u16string& holder) {
  content::WebContents* const taken = tab->GetContents();
  was_muted_ = taken->IsAudioMuted();
  const GURL url = taken->GetLastCommittedURL();
  const std::u16string title = taken->GetTitle();
  std::unique_ptr<content::WebContents> stand_in = CreateStandIn(taken, holder);
  content::WebContents* const shown = stand_in.get();
  TabStripModel* const model =
      tab->GetBrowserWindowInterface()->GetTabStripModel();
  std::unique_ptr<content::WebContents> contents =
      model->DiscardWebContents(taken, std::move(stand_in));
  // It could be from the last time that it came back.
  model->SetTabNeedsAttention(shown, false);
  // After it's in the tab, where the page finds who has it.
  LoadStandIn(shown, url, title);

  tab_ = tab->GetHandle();
  detach_subscription_ = tab->RegisterWillDetach(
      base::BindRepeating(&GivenTab::OnWillDetach, base::Unretained(this)));
  Observe(shown);
  return contents;
}

void GivenTab::Return(std::unique_ptr<content::WebContents> contents) {
  Observe(nullptr);
  detach_subscription_ = {};
  tabs::TabInterface* const tab = tab_.Get();
  if (!tab) {
    return;
  }
  contents->SetAudioMuted(was_muted_);
  if (!tab->IsVisible()) {
    contents->UpdateWebContentsVisibility(content::Visibility::HIDDEN);
  }
  TabStripModel* const model =
      tab->GetBrowserWindowInterface()->GetTabStripModel();
  // Nobody needs the other page anymore.
  model->DiscardWebContents(tab->GetContents(), std::move(contents));
  // It doesn't load anything, so nothing else says that its icon and its title
  // are others now.
  tab->GetContents()->NotifyNavigationStateChanged(
      content::INVALIDATE_TYPE_ALL);
  if (!tab->IsActivated()) {
    model->SetTabNeedsAttention(tab->GetContents(), true);
  }
}

void GivenTab::DidStartNavigation(content::NavigationHandle* navigation) {
  if (!navigation->IsInPrimaryMainFrame() || navigation->IsSameDocument() ||
      navigation->GetURL().host() == kGivenTabHost) {
    return;
  }
  // Later, because it's in the middle of it.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<GivenTab> tab, const GURL& url) {
                       if (tab) {
                         tab->delegate_->OnTabNavigated(std::string(tab->page_),
                                                        url);
                       }
                     },
                     weak_factory_.GetWeakPtr(), navigation->GetURL()));
}

void GivenTab::OnWillDetach(tabs::TabInterface* tab,
                            tabs::TabInterface::DetachReason reason) {
  if (reason != tabs::TabInterface::DetachReason::kDelete) {
    return;
  }
  Observe(nullptr);
  tab_ = tabs::TabHandle::Null();
  const bool with_window =
      tab->GetBrowserWindowInterface()->GetTabStripModel()->closing_all();
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<GivenTab> tab, bool with_window) {
                       if (tab) {
                         tab->delegate_->OnTabClosed(std::string(tab->page_),
                                                     with_window);
                       }
                     },
                     weak_factory_.GetWeakPtr(), with_window));
}

}  // namespace munkin
