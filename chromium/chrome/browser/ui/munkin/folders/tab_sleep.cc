// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/tab_sleep.h"

#include <set>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/performance_manager/public/user_tuning/user_tuning_utils.h"
#include "chrome/browser/resource_coordinator/lifecycle_unit_state.mojom.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/strip/strips.h"
#include "chrome/browser/ui/tabs/helium_pins_util.h"
#include "chrome/browser/ui/tabs/tab_close_types_data.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/performance_manager/public/performance_manager.h"
#include "components/tabs/public/split_tab_data.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"

namespace munkin {

namespace {

// Marks a tab whose beforeunload handlers run before it's put to sleep.
class PendingSleep : public content::WebContentsUserData<PendingSleep> {
 public:
  ~PendingSleep() override = default;

 private:
  friend class content::WebContentsUserData<PendingSleep>;

  explicit PendingSleep(content::WebContents* contents)
      : content::WebContentsUserData<PendingSleep>(*contents) {}

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(PendingSleep);

}  // namespace

TabSleep::TabSleep(BrowserWindowInterface* browser) : browser_(*browser) {}

TabSleep::~TabSleep() = default;

// static
bool TabSleep::IsAsleep(content::WebContents* contents) {
  return helium_pins::IsHibernated(contents);
}

void TabSleep::Sleep(const std::vector<tabs::TabInterface*>& tabs) {
  // The model may be in the middle of something.
  for (const tabs::TabInterface* tab : tabs) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&TabSleep::Request, weak_factory_.GetWeakPtr(),
                       tab->GetHandle()));
  }
}

bool TabSleep::OnBeforeUnloadFired(tabs::TabInterface* tab,
                                   bool proceed,
                                   bool closing_window) {
  content::WebContents* const contents = tab->GetContents();
  if (!PendingSleep::FromWebContents(contents)) {
    return false;
  }
  contents->RemoveUserData(PendingSleep::UserDataKey());
  // It may be closing for real by now.
  if (closing_window || TabCloseTypesData::FromWebContents(contents)) {
    return false;
  }
  if (proceed) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&TabSleep::SleepNow, weak_factory_.GetWeakPtr(),
                       tab->GetHandle()));
  }
  return true;
}

bool TabSleep::IsAwake(const tabs::TabInterface* tab) const {
  // The ones that are being shown again are waking up.
  const TabStripModel* const model = browser_->GetTabStripModel();
  const int index = model->GetIndexOfTab(tab);
  return !IsAsleep(tab->GetContents()) ||
         (index != TabStripModel::kNoTab && model->IsTabInForeground(index));
}

void TabSleep::Request(tabs::TabHandle handle) {
  const tabs::TabInterface* const tab = handle.Get();
  if (!tab || !IsAwake(tab)) {
    return;
  }
  content::WebContents* const contents = tab->GetContents();
  // While DevTools is still asking about its own things, the page waits.
  if (PendingSleep::FromWebContents(contents) &&
      DevToolsWindow::GetInstanceForInspectedWebContents(contents) &&
      !DevToolsWindow::NeedsToInterceptBeforeUnload(contents)) {
    return;
  }
  if (DevToolsWindow::InterceptPageBeforeUnload(contents)) {
    PendingSleep::CreateForWebContents(contents);
    return;
  }
  if (contents->NeedToFireBeforeUnloadOrUnloadEvents()) {
    PendingSleep::CreateForWebContents(contents);
    contents->DispatchBeforeUnload(/*auto_cancel=*/false);
    return;
  }
  contents->RemoveUserData(PendingSleep::UserDataKey());
  SleepNow(handle);
}

void TabSleep::SleepNow(tabs::TabHandle handle) {
  tabs::TabInterface* const tab = handle.Get();
  if (!tab || tab->GetBrowserWindowInterface() != &browser_.get() ||
      !IsAwake(tab) ||
      !performance_manager::PerformanceManager::IsAvailable()) {
    return;
  }

  TabStripModel* const model = browser_->GetTabStripModel();
  if (!Strips::TakeOut(tab) &&
      model->IsTabInForeground(model->GetIndexOfTab(tab))) {
    std::set<tabs::TabInterface*> leaving = {tab};
    if (tab->GetSplit()) {
      const std::vector<tabs::TabInterface*> split =
          model->GetSplitData(*tab->GetSplit())->ListTabs();
      leaving.insert(split.begin(), split.end());
    }
    helium_pins::ActivateReplacementTab(&browser_.get(), leaving,
                                        /*keep_window=*/true);
  }

  if (base::WeakPtr<performance_manager::PageNode> page_node =
          performance_manager::PerformanceManager::
              GetPrimaryPageNodeForWebContents(tab->GetContents())) {
    performance_manager::user_tuning::DiscardPage(
        page_node.get(), ::mojom::LifecycleUnitDiscardReason::EXTERNAL,
        /*ignore_minimum_time_in_background=*/true);
  }
}

}  // namespace munkin
