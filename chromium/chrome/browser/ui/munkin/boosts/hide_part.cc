// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/hide_part.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "chrome/browser/ui/munkin/boosts/boost_store.h"
#include "chrome/browser/ui/munkin/boosts/tab_boosts.h"
#include "chrome/browser/ui/toasts/api/toast_id.h"
#include "chrome/browser/ui/toasts/toast_controller.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "ui/gfx/geometry/point.h"

namespace munkin {

namespace {

constexpr char kSiteKey[] = "site";
constexpr char kSpaceKey[] = "space";
constexpr char kSelectorKey[] = "selector";

void Hide(base::WeakPtr<TabBoosts> boosts,
          std::optional<TabBoosts::Part> part) {
  if (!boosts || !part) {
    return;
  }
  Boost boost = boosts->GetBoost();
  if (boost.hidden.size() >= Boost::kMaxHiddenParts) {
    return;
  }
  boost.hidden.push_back(part->part);
  boost.is_on = true;
  boosts->SetBoost(boost);

  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(boosts->web_contents());
  BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface() : nullptr;
  ToastController* const toasts =
      browser ? ToastController::From(browser) : nullptr;
  if (toasts) {
    ToastParams params(ToastId::kMunkinPartHidden);
    params.action_button_callback_data =
        base::Value(base::DictValue()
                        .Set(kSiteKey, boosts->GetSite())
                        .Set(kSpaceKey, boosts->GetSpace())
                        .Set(kSelectorKey, part->part.selector));
    toasts->MaybeShowToast(std::move(params));
  }
}

}  // namespace

void HidePartAt(content::WebContents* contents, const gfx::Point& point) {
  if (TabBoosts* const boosts = TabBoosts::FromWebContents(contents)) {
    boosts->GetPartAt(point, base::BindOnce(&Hide, boosts->GetWeakPtr()));
  }
}

void ShowPartAgain(BrowserWindowInterface* browser, const base::Value& part) {
  const base::DictValue& dict = part.GetDict();
  const std::string& site = *dict.FindString(kSiteKey);
  const std::string& space = *dict.FindString(kSpaceKey);
  PrefService& prefs = *browser->GetProfile()->GetPrefs();
  Boost boost = GetBoost(prefs, site, space);
  std::erase_if(boost.hidden, [&](const Boost::HiddenPart& hidden) {
    return hidden.selector == *dict.FindString(kSelectorKey);
  });
  SetBoost(prefs, site, space, boost);
}

}  // namespace munkin
