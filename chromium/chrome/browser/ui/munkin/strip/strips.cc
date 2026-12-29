// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/strips.h"

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/munkin/strip/tab_strip_state.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "chrome/grit/generated_resources.h"
#include "components/tabs/public/tab_interface.h"

namespace munkin {

DEFINE_USER_DATA(Strips);

// static
bool Strips::AreEnabled(BrowserWindowInterface* browser) {
  const Strips* const strips =
      browser ? Get(browser->GetUnownedUserDataHost()) : nullptr;
  return strips && strips->IsEnabled();
}

// static
void Strips::Toggle(BrowserWindowInterface* browser,
                    const tab_groups::TabGroupId& group) {
  if (AreEnabled(browser)) {
    Get(browser->GetUnownedUserDataHost())->ToggleStrip(group);
  }
}

// static
bool Strips::CanPutTogether(const tabs::TabInterface* tab) {
  const Strips* const strips = From(tab);
  return strips && strips->IsEnabled() && !tab->IsPinned() && !tab->IsSplit();
}

// static
bool Strips::PutTogether(TabStripModel* model,
                         const std::vector<int>& indices) {
  BrowserWindowInterface* const browser =
      model->delegate()->GetBrowserWindowInterface();
  return AreEnabled(browser) &&
         Get(browser->GetUnownedUserDataHost())->PutSideBySide(indices);
}

// static
bool Strips::IsInView(const tabs::TabInterface* tab) {
  const Strips* const strips = From(tab);
  return strips && strips->IsTabInView(tab);
}

// static
std::vector<Strips::PageInView> Strips::GetBehindGlance(
    BrowserWindowInterface* browser) {
  return AreEnabled(browser)
             ? Get(browser->GetUnownedUserDataHost())->GetPagesBehind()
             : std::vector<PageInView>();
}

// static
bool Strips::TakeOut(tabs::TabInterface* tab) {
  Strips* const strips = From(tab);
  return strips && strips->IsEnabled() && strips->TakeTabOut(tab);
}

// static
std::optional<int> Strips::GetSizeLabel(const tabs::TabInterface* tab) {
  const Strips* const strips = From(tab);
  if (!strips || !strips->IsEnabled() || !tab->GetGroup() ||
      !Folders::IsStrip(*tab->GetGroup())) {
    return std::nullopt;
  }
  return GetTabStripState(tab->GetHandle()).is_whole
             ? IDS_MUNKIN_STRIP_TAKE_HALF
             : IDS_MUNKIN_STRIP_TAKE_WHOLE;
}

// static
void Strips::ToggleSize(tabs::TabInterface* tab) {
  if (GetSizeLabel(tab)) {
    From(tab)->SetWhole(tab, !GetTabStripState(tab->GetHandle()).is_whole);
  }
}

// static
void Strips::RunCommand(BrowserWindowInterface* browser, int command_id) {
  if (AreEnabled(browser)) {
    Get(browser->GetUnownedUserDataHost())->Run(command_id);
  }
}

// static
Strips* Strips::From(const tabs::TabInterface* tab) {
  // Tabs that are between windows, like the ones being dragged, have none.
  const BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  return browser ? Get(const_cast<BrowserWindowInterface*>(browser)
                           ->GetUnownedUserDataHost())
                 : nullptr;
}

}  // namespace munkin
