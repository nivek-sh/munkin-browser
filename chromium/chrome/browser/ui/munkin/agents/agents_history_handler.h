// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_HISTORY_HANDLER_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_HISTORY_HANDLER_H_

#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "content/public/browser/web_ui_message_handler.h"

namespace munkin {

class AgentsService;

// Does what the pages of the settings with the history of the agents ask for.
class AgentsHistoryHandler : public content::WebUIMessageHandler {
 public:
  explicit AgentsHistoryHandler(AgentsService* service);
  AgentsHistoryHandler(const AgentsHistoryHandler&) = delete;
  AgentsHistoryHandler& operator=(const AgentsHistoryHandler&) = delete;
  ~AgentsHistoryHandler() override;

 private:
  // The sites where the agents can go or not.
  struct Lists {
    Lists();
    Lists(Lists&&);
    Lists& operator=(Lists&&);
    ~Lists();

    friend bool operator==(const Lists&, const Lists&) = default;

    std::vector<AgentProfile> profiles;
    std::vector<std::string> blocked_sites;
  };

  // content::WebUIMessageHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

  // Each one has the id of the callback of the page first.
  void GetRuns(const base::ListValue& args);
  void GetRun(const base::ListValue& args);
  void DeleteRuns(const base::ListValue& args);
  void ChangeSites(const base::ListValue& args);
  void UndoSites(const base::ListValue& args);

  void OnRuns(const std::string& callback, std::vector<AgentRun> runs);
  void OnRun(const std::string& callback,
             const std::string& id,
             std::vector<AgentRun> runs);

  Lists CopyLists() const;

  // It's one of the profile, which the page belongs to.
  const raw_ref<AgentsService> service_;
  base::CallbackListSubscription activity_subscription_;
  // Tells the page that there's more, not at every step.
  base::OneShotTimer activity_timer_;
  // Before and after the last change of the page, to take it back.
  Lists before_;
  Lists after_;
  base::WeakPtrFactory<AgentsHistoryHandler> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_HISTORY_HANDLER_H_
