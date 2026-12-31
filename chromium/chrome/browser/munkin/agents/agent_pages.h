// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGES_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGES_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/types/expected.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/agent_tabs.h"
#include "chrome/browser/munkin/agents/given_tab.h"
#include "chrome/browser/munkin/agents/page_driver.h"

class GURL;

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

class AgentsService;
struct AgentProfile;
struct SpacePermissions;

// The pages of an agent. They close with it, except the ones of the tabs that
// the person has given it, which go back there.
class AgentPages : public AgentPage::Owner, public GivenTab::Delegate {
 public:
  // Returns what the agent can do now, or null if it's nothing.
  using GetPermissionsCallback = base::RepeatingCallback<const AgentProfile*()>;

  // `questions` has to live longer.
  AgentPages(AgentsService* service,
             AgentQuestions* questions,
             GetPermissionsCallback get_permissions);
  AgentPages(const AgentPages&) = delete;
  AgentPages& operator=(const AgentPages&) = delete;
  ~AgentPages() override;

  const std::vector<std::unique_ptr<AgentPage>>& pages() const {
    return pages_;
  }
  AgentPage* Find(std::string_view id);

  // Returns why the agent can't open pages in `space`, or go to `url` with one
  // of them, even if the person allows it.
  std::optional<PageError> CheckSpace(const std::string& space);
  std::optional<PageError> CheckUrl(const std::string& space, const GURL& url);

  // Whether a page in `space` can be at `url`. `page` is the one, or null if
  // it's for a new one.
  SiteDecision Decide(const std::string& space,
                      const GURL& url,
                      const AgentPage* page) const;
  // The person lets the agent go to `site` in `space` until it closes.
  void AllowSite(const std::string& space, const std::string& site);

  // Returns a new page in `space`, with nothing in it yet.
  base::expected<AgentPage*, PageError> Open(const std::string& space);

  // Closes the ones that can't be where they are anymore, except the ones that
  // the person is using.
  void CloseNotAllowed();
  // Closes all of them, and ends what the agent was doing there with `error`.
  void CloseAll(const PageError& error);

  // Forgets what the person has only allowed until the program closed.
  void OnProgramGone();

  // Lets the person use `page`, as in AgentPage.
  void GiveToPerson(AgentPage& page, AgentPage::Helper* helper);
  // The agent can use again all the ones that the person had.
  void TakeBack();
  // Takes `page` away from the agent, for good.
  std::unique_ptr<content::WebContents> GiveAway(AgentPage& page);

  // Returns nothing if the person can give `tab` to the agent.
  std::optional<NoTab> CheckTab(tabs::TabInterface* tab);
  // Gives it to the agent, which is called `name`, and returns the page that it
  // has now.
  AgentPage& TakeTab(tabs::TabInterface* tab, const std::u16string& name);
  // Returns the tab where `page` was, or null if it wasn't in one.
  tabs::TabInterface* GetTab(const AgentPage& page) const;
  // Puts `page` back in its tab as it is, and ends what the agent was doing
  // there with `error`.
  void ReturnTab(AgentPage& page, const PageError& error);
  void ReturnAllTabs(const PageError& error);

  void set_is_watched(bool is_watched) { is_watched_ = is_watched; }

  // PageGuard::Delegate:
  SiteDecision DecideVisit(const PageGuard& page, const GURL& url) override;
  SiteDecision DecideForm(const PageGuard& page, const GURL& url) override;
  void AskToVisit(PageGuard& page,
                  const GURL& url,
                  bool sends_form,
                  AnswerCallback callback) override;
  void AskToSendForm(PageGuard& page,
                     const GURL& url,
                     AnswerCallback callback) override;
  void AskToDownload(PageGuard& page,
                     const GURL& url,
                     const base::FilePath& name,
                     int64_t size,
                     AnswerCallback callback) override;
  void OnBlocked(PageGuard& page, const GURL& url, bool is_form) override;

  // AgentPage::Owner:
  bool CanAddPage() override;
  bool CanAskToDownload() override;
  void AskAboutDialog(AgentPage& page,
                      const std::string& text,
                      AnswerCallback callback) override;
  bool IsAskingInProgram() override;
  void ForgetQuestions(const AgentPage& page) override;
  bool IsWatched() override;
  void OnPageChanged() override;
  std::string AddOpenedPage(
      const AgentPage& opener,
      std::unique_ptr<content::WebContents> contents) override;
  void ClosePage(AgentPage* page) override;
  void OnPageDone(AgentPage* page) override;
  void OnPageAsleep(AgentPage* page) override;

  // GivenTab::Delegate:
  void OnTabClosed(const std::string& page, bool with_window) override;
  void OnTabNavigated(const std::string& page, const GURL& url) override;

 private:
  SiteDecision Decide(const std::string& space,
                      const GURL& url,
                      const std::vector<std::string>& allowed_once) const;
  // Returns null if it isn't open.
  AgentPage* Find(const PageGuard& guard);
  // Asks the person while `page`, which can be null, waits. `callback` runs
  // before the page goes on.
  void Ask(AgentPage* page,
           AgentQuestion question,
           base::OnceCallback<void(const AgentAnswer&)> callback);

  // Returns null if the space doesn't exist for the agent.
  const SpacePermissions* GetPermissions(const std::string& space) const;
  // The id of the next page.
  std::string GetNextId() const;
  AgentPage* Add(const std::string& space,
                 std::unique_ptr<content::WebContents> contents);

  const raw_ref<AgentsService> service_;
  const raw_ref<AgentQuestions> questions_;
  const GetPermissionsCallback get_permissions_;
  // The ones of AllowSite(), by the id of their space.
  std::map<std::string, std::vector<std::string>> allowed_sites_;
  int last_id_ = 0;
  bool is_watched_ = false;
  // By the id of the page that was there.
  std::map<std::string, std::unique_ptr<GivenTab>> given_tabs_;
  std::vector<std::unique_ptr<AgentPage>> pages_;
  base::WeakPtrFactory<AgentPages> weak_factory_{this};
};

// Why an agent can't use `site`.
PageError MakeSiteError(std::string_view site);
PageError MakeTooManyPagesError();
// Why it can't use the page of a tab anymore.
PageError MakeTakenBackError();

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGES_H_
