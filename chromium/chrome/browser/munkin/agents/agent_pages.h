// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGES_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGES_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/types/expected.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/page_driver.h"

class GURL;

namespace munkin {

class AgentsService;
struct AgentProfile;
struct SpacePermissions;

// The pages of an agent. They close with it.
class AgentPages : public AgentPage::Owner {
 public:
  // Returns what the agent can do now, or null if it's nothing.
  using GetPermissionsCallback = base::RepeatingCallback<const AgentProfile*()>;

  AgentPages(AgentsService* service, GetPermissionsCallback get_permissions);
  AgentPages(const AgentPages&) = delete;
  AgentPages& operator=(const AgentPages&) = delete;
  ~AgentPages() override;

  const std::vector<std::unique_ptr<AgentPage>>& pages() const {
    return pages_;
  }
  AgentPage* Find(std::string_view id);

  // Returns why the agent can't open pages in `space`, or go to `url` with one
  // of them.
  std::optional<PageError> CheckSpace(const std::string& space);
  std::optional<PageError> CheckUrl(const std::string& space, const GURL& url);

  // Returns a new page in `space`, with nothing in it yet.
  base::expected<AgentPage*, PageError> Open(const std::string& space);

  // Closes the ones that can't be where they are anymore.
  void CloseNotAllowed();

  // AgentPage::Owner:
  bool CanVisit(const std::string& space, const GURL& url) override;
  bool CanAddPage() override;
  std::string AddOpenedPage(
      const AgentPage& opener,
      std::unique_ptr<content::WebContents> contents) override;
  void ClosePage(AgentPage* page) override;

 private:
  // Returns null if the space doesn't exist for the agent.
  const SpacePermissions* GetPermissions(const std::string& space) const;
  AgentPage* Add(const std::string& space,
                 std::unique_ptr<content::WebContents> contents);

  const raw_ref<AgentsService> service_;
  const GetPermissionsCallback get_permissions_;
  int last_id_ = 0;
  std::vector<std::unique_ptr<AgentPage>> pages_;
};

// Why an agent can't use `site`.
PageError MakeSiteError(std::string_view site);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGES_H_
