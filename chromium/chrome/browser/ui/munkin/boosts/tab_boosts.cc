// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/tab_boosts.h"

#include <utility>

#include "base/functional/bind.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/boosts/boost_css.h"
#include "chrome/browser/ui/munkin/boosts/boost_store.h"
#include "chrome/browser/ui/munkin/boosts/page_scripts.h"
#include "chrome/browser/ui/munkin/spaces/site_rules.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/common/munkin/boost_agent.mojom.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/page_type.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"

namespace munkin {

namespace {

// What it says about the extensions must be what people see.
constexpr std::string_view kExtensionStore = "chromewebstore.google.com";

std::string GetSiteToChange(const GURL& url) {
  return url.host() == kExtensionStore ? std::string() : GetSite(url);
}

std::optional<TabBoosts::Part> ParsePart(base::Value value) {
  const base::DictValue* const dict = value.GetIfDict();
  const std::string* const selector =
      dict ? dict->FindString("selector") : nullptr;
  if (!selector || !IsSafeSelector(*selector)) {
    return std::nullopt;
  }
  TabBoosts::Part part;
  part.part.selector = *selector;
  if (const std::string* const name = dict->FindString("name")) {
    part.part.name = *name;
  }
  const std::string* const similar = dict->FindString("similar");
  const int count = dict->FindInt("count").value_or(0);
  if (similar && IsSafeSelector(*similar) && count > 1) {
    part.similar = *similar;
    part.similar_count = count;
  }
  return part;
}

}  // namespace

TabBoosts::TabBoosts(content::WebContents* contents)
    : content::WebContentsObserver(contents),
      content::WebContentsUserData<TabBoosts>(*contents) {
  pref_registrar_.Init(&prefs());
  pref_registrar_.Add(kBoostsPref, base::BindRepeating(&TabBoosts::Update,
                                                       base::Unretained(this)));
}

TabBoosts::~TabBoosts() = default;

// static
bool TabBoosts::CanChange(content::WebContents* contents) {
  const TabBoosts* const boosts = FromWebContents(contents);
  return boosts && !boosts->GetSite().empty();
}

// static
bool TabBoosts::IsPageDark(content::WebContents* contents) {
  const TabBoosts* const boosts = FromWebContents(contents);
  if (!boosts) {
    return false;
  }
  const Boost boost = boosts->GetBoost();
  return boost.is_on && boost.is_dark;
}

std::string TabBoosts::GetSite() const {
  const content::NavigationEntry* const entry =
      web_contents()->GetController().GetLastCommittedEntry();
  return entry && entry->GetPageType() == content::PAGE_TYPE_NORMAL
             ? GetSiteToChange(entry->GetURL())
             : std::string();
}

std::string TabBoosts::GetSpace() const {
  return TabSpaces::GetSpace(
      tabs::TabInterface::MaybeGetFromContents(web_contents()));
}

PrefService& TabBoosts::prefs() const {
  return *Profile::FromBrowserContext(web_contents()->GetBrowserContext())
              ->GetPrefs();
}

Boost TabBoosts::GetBoost() const {
  return GetBoostFor(GetSite());
}

void TabBoosts::SetBoost(const Boost& boost) {
  const std::string site = GetSite();
  if (site.empty()) {
    return;
  }
  if (preview_) {
    SetPreview(boost);
  } else {
    // It comes back through the pref.
    munkin::SetBoost(prefs(), site, GetSpace(), boost);
  }
}

void TabBoosts::SetPreview(std::optional<Boost> boost) {
  preview_ = std::move(boost);
  preview_site_ = GetSite();
  Update();
}

void TabBoosts::PickPart(PartCallback callback) {
  Run(GetPickScript(l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_PICK_HELP)),
      base::BindOnce(&ParsePart).Then(std::move(callback)));
  web_contents()->Focus();
}

void TabBoosts::StopPicking() {
  Run(GetStopPickingScript(), base::DoNothing());
}

void TabBoosts::GetPartAt(const gfx::Point& point, PartCallback callback) {
  content::RenderWidgetHostView* const view =
      web_contents()->GetRenderWidgetHostView();
  const int width = view ? view->GetViewBounds().width() : 0;
  if (width <= 0) {
    std::move(callback).Run(std::nullopt);
    return;
  }
  Run(GetPartAtScript(point.x(), point.y(), width),
      base::BindOnce(&ParsePart).Then(std::move(callback)));
}

void TabBoosts::GetOutline(
    base::OnceCallback<void(const std::string&)> callback) {
  Run(GetOutlineScript(), base::BindOnce([](base::Value outline) {
                            return outline.is_string() ? outline.GetString()
                                                       : std::string();
                          }).Then(std::move(callback)));
}

base::CallbackListSubscription TabBoosts::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

base::WeakPtr<TabBoosts> TabBoosts::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void TabBoosts::ReadyToCommitNavigation(content::NavigationHandle* handle) {
  if (!handle->IsInOutermostMainFrame() || handle->IsSameDocument() ||
      handle->IsServedFromBackForwardCache() ||
      handle->IsPrerenderedPageActivation()) {
    return;
  }
  const std::string site =
      handle->IsErrorPage() ? std::string() : GetSiteToChange(handle->GetURL());
  // Only web pages, and what comes after them in the same frame.
  if (!site.empty() || handle->GetURL().SchemeIsHTTPOrHTTPS()) {
    Send(handle->GetRenderFrameHost(), GetStyle(GetBoostFor(site)),
         /*is_for_next_document=*/true);
  }
}

void TabBoosts::DidFinishNavigation(content::NavigationHandle* handle) {
  if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted() ||
      handle->IsSameDocument()) {
    return;
  }
  if (preview_ && preview_site_ != GetSite()) {
    preview_.reset();
  }
  const Boost boost = GetBoost();
  style_ = GetStyle(boost);
  is_dark_ = boost.is_on && boost.is_dark;
  if (handle->IsServedFromBackForwardCache() ||
      handle->IsPrerenderedPageActivation()) {
    // It may be from before the last change.
    Send(handle->GetRenderFrameHost(), style_, /*is_for_next_document=*/false);
  }
  changed_callbacks_.Notify();
}

void TabBoosts::OnVisibilityChanged(content::Visibility visibility) {
  // It may have gone to another space.
  if (visibility == content::Visibility::VISIBLE) {
    Update();
  }
}

Boost TabBoosts::GetBoostFor(const std::string& site) const {
  if (site.empty()) {
    return Boost();
  }
  return preview_ && preview_site_ == site
             ? *preview_
             : munkin::GetBoost(prefs(), site, GetSpace());
}

// static
TabBoosts::Style TabBoosts::GetStyle(const Boost& boost) {
  return {.css = GetBoostCss(boost),
          .text_zoom = boost.is_on ? boost.text_size / 100.0f : 1,
          .needs_background = boost.is_on && boost.color};
}

void TabBoosts::Send(content::RenderFrameHost* frame,
                     const Style& style,
                     bool is_for_next_document) {
  mojo::AssociatedRemote<mojom::BoostAgent> agent;
  frame->GetRemoteAssociatedInterfaces()->GetInterface(&agent);
  agent->SetStyle(style.css, style.text_zoom, style.needs_background,
                  is_for_next_document);
}

void TabBoosts::Run(const std::u16string& script,
                    base::OnceCallback<void(base::Value)> callback) {
  content::RenderFrameHost* const frame = web_contents()->GetPrimaryMainFrame();
  if (GetSite().empty() || !frame->IsRenderFrameLive()) {
    std::move(callback).Run(base::Value());
    return;
  }
  auto agent = std::make_unique<mojo::AssociatedRemote<mojom::BoostAgent>>();
  frame->GetRemoteAssociatedInterfaces()->GetInterface(agent.get());
  mojom::BoostAgent* const agent_ptr = agent->get();
  // It has to be there until it answers.
  agent_ptr->RunScript(
      script,
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(
              [](std::unique_ptr<mojo::AssociatedRemote<mojom::BoostAgent>>,
                 base::OnceCallback<void(base::Value)> callback,
                 base::Value result) {
                std::move(callback).Run(std::move(result));
              },
              std::move(agent), std::move(callback)),
          base::Value()));
}

void TabBoosts::Update() {
  const Boost boost = GetBoost();
  const Style style = GetStyle(boost);
  if (style != style_) {
    style_ = style;
    content::RenderFrameHost* const frame =
        web_contents()->GetPrimaryMainFrame();
    if (frame->IsRenderFrameLive()) {
      Send(frame, style, /*is_for_next_document=*/false);
    }
  }
  const bool is_dark = boost.is_on && boost.is_dark;
  if (is_dark != is_dark_) {
    is_dark_ = is_dark;
    web_contents()->OnWebPreferencesChanged();
  }
  changed_callbacks_.Notify();
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(TabBoosts);

}  // namespace munkin
