// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_PAGE_GUARD_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_PAGE_GUARD_H_

#include "base/functional/callback.h"
#include "content/public/browser/web_contents_user_data.h"

class GURL;

namespace content {
class NavigationThrottleRegistry;
class WebContents;
}  // namespace content

namespace munkin {

// Marks the pages of the agents, and keeps them where they can be. It's there
// from before they load anything.
class PageGuard : public content::WebContentsUserData<PageGuard> {
 public:
  using CanVisitCallback = base::RepeatingCallback<bool(const GURL& url)>;
  using BlockedCallback = base::RepeatingCallback<void(const GURL& url)>;

  PageGuard(const PageGuard&) = delete;
  PageGuard& operator=(const PageGuard&) = delete;
  ~PageGuard() override;

  // Whether `contents`, which can be null, is of an agent. What would show
  // something to the person, or open other programs, can't happen in them.
  static bool IsAgentPage(content::WebContents* contents);

  static void MaybeCreateAndAddThrottle(
      content::NavigationThrottleRegistry& registry);

  bool CanVisit(const GURL& url) const { return can_visit_.Run(url); }

  // `callback` runs when the page tries to go where it can't.
  void set_blocked_callback(BlockedCallback callback) {
    on_blocked_ = std::move(callback);
  }
  void OnBlocked(const GURL& url);

 private:
  friend class content::WebContentsUserData<PageGuard>;
  PageGuard(content::WebContents* contents, CanVisitCallback can_visit);

  const CanVisitCallback can_visit_;
  BlockedCallback on_blocked_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_PAGE_GUARD_H_
