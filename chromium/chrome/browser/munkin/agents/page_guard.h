// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_PAGE_GUARD_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_PAGE_GUARD_H_

#include <cstdint>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "content/public/browser/web_contents_user_data.h"

class GURL;

namespace base {
class FilePath;
}  // namespace base

namespace content {
class DownloadManager;
class NavigationThrottleRegistry;
class WebContents;
}  // namespace content

namespace download {
class DownloadItem;
}  // namespace download

namespace munkin {

// Marks the pages of the agents, and keeps them where they can be. It's there
// from before they load anything.
class PageGuard : public content::WebContentsUserData<PageGuard> {
 public:
  // Decides for all the pages of an agent.
  class Delegate {
   public:
    using AnswerCallback = base::OnceCallback<void(bool is_allowed)>;

    // Whether `page` can be at `url`, or can use a frame of it.
    virtual SiteDecision DecideVisit(const PageGuard& page,
                                     const GURL& url) = 0;
    // The same for sending a form to `url`, where it can be.
    virtual SiteDecision DecideForm(const PageGuard& page, const GURL& url) = 0;

    // These ask the person. What the page is doing waits until `callback` runs.
    virtual void AskToVisit(PageGuard& page,
                            const GURL& url,
                            bool sends_form,
                            AnswerCallback callback) = 0;
    virtual void AskToSendForm(PageGuard& page,
                               const GURL& url,
                               AnswerCallback callback) = 0;
    // `size` is -1 if it isn't known.
    virtual void AskToDownload(PageGuard& page,
                               const GURL& url,
                               const base::FilePath& name,
                               int64_t size,
                               AnswerCallback callback) = 0;

    // The page has tried to go to `url`, or to send it a form, and it can't.
    virtual void OnBlocked(PageGuard& page, const GURL& url, bool is_form) = 0;

   protected:
    virtual ~Delegate() = default;
  };

  PageGuard(const PageGuard&) = delete;
  PageGuard& operator=(const PageGuard&) = delete;
  ~PageGuard() override;

  // Whether `contents`, which can be null, is of an agent, and the agent is who
  // uses it now. What would show something to the person, or open other
  // programs, can't happen in them.
  static bool IsAgentPage(content::WebContents* contents);

  static void MaybeCreateAndAddThrottle(
      content::NavigationThrottleRegistry& registry);

  // Whether `item` has to wait for the person, because it's from the page of an
  // agent.
  static bool MustHoldDownload(const download::DownloadItem* item);
  // If the person allows it, `callback` runs. Otherwise, the item is gone.
  static void HoldDownload(download::DownloadItem* item,
                           base::OnceClosure callback);
  // Whether an agent has downloaded it. These don't open on their own, nor ask
  // where to go.
  static bool IsAgentDownload(const download::DownloadItem* item);
  static bool IsAgentDownload(content::DownloadManager* manager,
                              const base::FilePath& path);

  Delegate& delegate() const { return *delegate_; }
  const std::string& space() const { return space_; }

  // The sites that the person allows only for this page, as in agent_sites.h.
  // The pages that it opens have them too.
  const std::vector<std::string>& allowed_sites() const {
    return allowed_sites_;
  }
  void AllowSite(const std::string& site);

  // Whether the person is using the page themselves, so it's like any other of
  // them. The pages that it opens are of them too.
  bool is_of_person() const { return is_of_person_; }
  void set_is_of_person(bool is_of_person) { is_of_person_ = is_of_person; }

 private:
  friend class content::WebContentsUserData<PageGuard>;
  // `opener` is the one that has opened it, or null.
  PageGuard(content::WebContents* contents,
            Delegate* delegate,
            const std::string& space,
            const PageGuard* opener);

  const raw_ref<Delegate> delegate_;
  const std::string space_;
  std::vector<std::string> allowed_sites_;
  bool is_of_person_ = false;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_PAGE_GUARD_H_
