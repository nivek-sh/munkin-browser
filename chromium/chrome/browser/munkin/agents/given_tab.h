// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_GIVEN_TAB_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_GIVEN_TAB_H_

#include <memory>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents_observer.h"

class GURL;

namespace content {
class NavigationHandle;
class WebContents;
}  // namespace content

namespace munkin {

// A tab of the person whose page an agent has for a while. The tab stays where
// it was, with another page that says who has it, and it can't go to sleep.
class GivenTab : public content::WebContentsObserver {
 public:
  // What the person can do with the tab in the meantime. They run later, so
  // they can destroy this.
  class Delegate {
   public:
    // It has closed. If all its window has, the agent can go on.
    virtual void OnTabClosed(const std::string& page, bool with_window) = 0;
    // They want to go to `url` in it.
    virtual void OnTabNavigated(const std::string& page, const GURL& url) = 0;

   protected:
    virtual ~Delegate() = default;
  };

  // `page` is the id of the page that the agent uses. `delegate` has to live
  // longer.
  GivenTab(Delegate* delegate, std::string page);
  GivenTab(const GivenTab&) = delete;
  GivenTab& operator=(const GivenTab&) = delete;
  ~GivenTab() override;

  // Whether an agent could use what is in `tab`: a page of the web that isn't
  // in the middle of something with the person.
  static bool CanTake(tabs::TabInterface* tab);

  // Returns what was in `tab`, which has to be one for CanTake(), to give it to
  // `holder`.
  std::unique_ptr<content::WebContents> Take(tabs::TabInterface* tab,
                                             const std::u16string& holder);
  // Puts it back as it is now. It has to be free of what the agent needed. If
  // the tab is gone, so are the contents.
  void Return(std::unique_ptr<content::WebContents> contents);

  // Returns null if it has closed.
  tabs::TabInterface* tab() const { return tab_.Get(); }

  // content::WebContentsObserver:
  void DidStartNavigation(content::NavigationHandle* navigation) override;

 private:
  void OnWillDetach(tabs::TabInterface* tab,
                    tabs::TabInterface::DetachReason reason);

  const raw_ref<Delegate> delegate_;
  const std::string page_;
  tabs::TabHandle tab_ = tabs::TabHandle::Null();
  bool was_muted_ = false;
  base::CallbackListSubscription detach_subscription_;
  base::WeakPtrFactory<GivenTab> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_GIVEN_TAB_H_
