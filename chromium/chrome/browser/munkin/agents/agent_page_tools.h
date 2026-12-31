// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_TOOLS_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_TOOLS_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_pages.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/page_driver.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "chrome/browser/munkin/agents/tool_answer.h"

namespace content {
class WebContents;
}  // namespace content

class GURL;

namespace munkin {

class AgentsService;

// The tools of an agent that work with pages: to read the tabs of the person,
// and to use its own pages.
class AgentPageTools {
 public:
  // `questions` has to live longer.
  AgentPageTools(AgentsService* service,
                 AgentQuestions* questions,
                 AgentPages::GetPermissionsCallback get_permissions);
  AgentPageTools(const AgentPageTools&) = delete;
  AgentPageTools& operator=(const AgentPageTools&) = delete;
  ~AgentPageTools();

  AgentPages& pages() { return pages_; }
  const AgentPages& pages() const { return pages_; }

  // Forgets what the person has only allowed until the program closed.
  void OnProgramGone();

  // Whether the agent can read the tab with the id `tab`, which is in `space`
  // and at `url`.
  SiteDecision DecideToRead(const std::string& tab,
                            const std::string& space,
                            const GURL& url) const;
  // The person lets the agent read the tabs of `space` that are at `site` until
  // it closes.
  void AllowToRead(const std::string& space, const std::string& site);

  // Answers to `tool`. The arguments are the ones that the bridge has checked.
  void Call(const std::string& tool,
            const base::DictValue& arguments,
            ToolAnswer answer);

 private:
  // A page that the agent can see now. It's only for the moment.
  struct View {
    std::string id;
    std::string space;
    raw_ptr<content::WebContents> contents;
    raw_ptr<PageDriver> driver;
    // Null for the tabs of the person.
    raw_ptr<AgentPage> page;
  };
  struct Action;
  struct Wait;
  using AllowedCallback =
      base::OnceCallback<void(const AgentAnswer&, ToolAnswer)>;

  void CallNow(const std::string& tool,
               const base::DictValue& arguments,
               ToolAnswer answer);
  void CallIfFree(const std::string& tool,
                  const base::DictValue& arguments,
                  ToolAnswer answer);

  // Asks the person, and runs `callback` if they allow it. Otherwise, it
  // answers why it can't go on.
  void Ask(AgentQuestion question, ToolAnswer answer, AllowedCallback callback);

  // They return nothing if it can't be used now, and then they answer why.
  std::optional<View> FindView(const std::string& id, ToolAnswer& answer);
  std::optional<View> FindTab(const std::string& id, ToolAnswer& answer);
  // Only for the pages of the agent, when the person isn't using them.
  AgentPage* FindPage(const std::string& id, ToolAnswer& answer);

  // Asks the person whether `page` can stay where it is, which is where they
  // have left it. Returns whether that's what it has to wait for, and then it
  // takes `answer`.
  bool AskToStay(AgentPage* page,
                 const std::string& tool,
                 const base::DictValue& arguments,
                 ToolAnswer& answer);

  // Returns the one to describe a tab.
  PageDriver* GetTabDriver(content::WebContents* contents);

  void Open(const base::DictValue& arguments, ToolAnswer answer);
  void OpenNow(const std::string& space,
               const GURL& url,
               bool is_allowed_once,
               ToolAnswer answer);
  void Navigate(const base::DictValue& arguments, ToolAnswer answer);
  // It goes to `url`, or as far as `offset` in its history if it's empty.
  void NavigateNow(const std::string& id,
                   const GURL& url,
                   int offset,
                   ToolAnswer answer);
  void OnNavigated(const std::string& id,
                   bool is_new,
                   ToolAnswer answer,
                   base::ScopedClosureRunner done,
                   std::optional<PageError> error);

  void Describe(const base::DictValue& arguments, ToolAnswer answer);
  void DescribeNow(const std::string& id,
                   const PageTextOptions& options,
                   ToolAnswer answer,
                   base::ScopedClosureRunner done);
  void OnDescribed(const std::string& id,
                   const PageTextOptions& options,
                   ToolAnswer answer,
                   base::ScopedClosureRunner done,
                   std::optional<PageTree> tree);

  void ReadText(const base::DictValue& arguments, ToolAnswer answer);
  void OnTextRead(const std::string& id,
                  int offset,
                  int max_chars,
                  ToolAnswer answer,
                  std::optional<std::string> text);

  void TakePicture(const base::DictValue& arguments, ToolAnswer answer);
  void OnDescribedForPicture(const std::string& id,
                             std::optional<std::string> ref,
                             ToolAnswer answer,
                             base::ScopedClosureRunner done,
                             std::optional<PageTree> tree);
  void OnPictureTaken(const std::string& id,
                      ToolAnswer answer,
                      base::ScopedClosureRunner done,
                      std::optional<std::vector<uint8_t>> picture);

  void Act(const base::DictValue& arguments,
           PageAction page_action,
           ToolAnswer answer);
  void DescribeToAct(Action action, ToolAnswer answer);
  void OnDescribedToAct(Action action,
                        ToolAnswer answer,
                        base::ScopedClosureRunner done,
                        std::optional<PageTree> tree);
  // Asks the person whether it can use a frame, which is what the agent has
  // chosen.
  void AskForFrame(const Action& action,
                   const PageElement& frame,
                   ToolAnswer answer);
  // Returns what to ask the person before `action`, which is on `element` or
  // on nothing in particular. It returns nothing if it can go on.
  std::optional<AgentQuestion> GetQuestion(Action& action,
                                           const PageTree& tree,
                                           const PageElement* element,
                                           const GURL& site);
  void OnActed(const std::string& id,
               bool is_upload,
               PageTree before,
               ToolAnswer answer,
               base::ScopedClosureRunner done,
               std::optional<PageError> error);
  void OnDescribedAfter(const std::string& id,
                        PageTree before,
                        ToolAnswer answer,
                        base::ScopedClosureRunner done,
                        std::optional<PageTree> after);

  void ListFiles(const base::DictValue& arguments, ToolAnswer answer);
  void Upload(const base::DictValue& arguments, ToolAnswer answer);
  void AskForHelp(const base::DictValue& arguments, ToolAnswer answer);

  void WaitFor(const base::DictValue& arguments, ToolAnswer answer);
  void CheckWait(Wait wait, ToolAnswer answer);
  void OnDescribedToWait(Wait wait,
                         ToolAnswer answer,
                         std::optional<PageTree> tree);

  // Returns what every answer says about the page.
  base::DictValue GetAbout(const View& view);

  const raw_ref<AgentsService> service_;
  const raw_ref<AgentQuestions> questions_;
  const AgentPages::GetPermissionsCallback get_permissions_;
  // The ones of AllowToRead(), by the id of their space.
  std::map<std::string, std::vector<std::string>> readable_sites_;
  // The tabs that it can read while they are at a site.
  std::set<std::pair<std::string, std::string>> readable_tabs_;
  AgentPages pages_;
  // By their contents, which each one knows if they are gone.
  std::map<content::WebContents*, std::unique_ptr<PageDriver>> tabs_;
  base::WeakPtrFactory<AgentPageTools> weak_factory_{this};
};

// Returns the id of a tab for the agent, like "t12".
std::string FormatTabId(int handle);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_TOOLS_H_
