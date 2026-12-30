// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/page_guard.h"

#include <memory>
#include <utility>

#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace munkin {

namespace {

// Whether a frame can have it. The others open programs, for example.
bool IsForFrames(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() || url.SchemeIs(url::kAboutScheme) ||
         url.SchemeIsBlob() || url.SchemeIs(url::kDataScheme);
}

class Throttle : public content::NavigationThrottle {
 public:
  using content::NavigationThrottle::NavigationThrottle;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override { return "MunkinAgentPages"; }

 private:
  ThrottleCheckResult Check() {
    content::NavigationHandle* const navigation = navigation_handle();
    const GURL& url = navigation->GetURL();
    PageGuard* const guard =
        PageGuard::FromWebContents(navigation->GetWebContents());
    if (navigation->IsInPrimaryMainFrame()) {
      if (guard->CanVisit(url)) {
        return PROCEED;
      }
      guard->OnBlocked(url);
      return CANCEL_AND_IGNORE;
    }
    if (navigation->IsInPrerenderedMainFrame()) {
      return CANCEL_AND_IGNORE;
    }
    return IsForFrames(url) ? PROCEED : CANCEL_AND_IGNORE;
  }
};

}  // namespace

PageGuard::PageGuard(content::WebContents* contents, CanVisitCallback can_visit)
    : content::WebContentsUserData<PageGuard>(*contents),
      can_visit_(std::move(can_visit)) {}

PageGuard::~PageGuard() = default;

// static
bool PageGuard::IsAgentPage(content::WebContents* contents) {
  return contents && FromWebContents(contents);
}

// static
void PageGuard::MaybeCreateAndAddThrottle(
    content::NavigationThrottleRegistry& registry) {
  if (IsAgentPage(registry.GetNavigationHandle().GetWebContents())) {
    registry.AddThrottle(std::make_unique<Throttle>(registry));
  }
}

void PageGuard::OnBlocked(const GURL& url) {
  if (on_blocked_) {
    on_blocked_.Run(url);
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(PageGuard);

}  // namespace munkin
