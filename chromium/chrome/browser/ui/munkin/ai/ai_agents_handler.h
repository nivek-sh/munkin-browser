// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_AGENTS_HANDLER_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_AGENTS_HANDLER_H_

#include <optional>
#include <string>
#include <utility>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "content/public/browser/web_ui_message_handler.h"

class BrowserWindowInterface;

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

class Agent;
class AgentsPresence;
class AgentsService;
class Conversation;

// Connects the page of the column with the agent that does things in the
// browser for the conversation of the space that its window shows. What it's
// asked for and what it answers go through AiPageHandler, as any question.
class AiAgentsHandler : public content::WebUIMessageHandler,
                        public AiService::Observer {
 public:
  AiAgentsHandler();
  AiAgentsHandler(const AiAgentsHandler&) = delete;
  AiAgentsHandler& operator=(const AiAgentsHandler&) = delete;
  ~AiAgentsHandler() override;

 private:
  // content::WebUIMessageHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

  // AiService::Observer:
  void OnConversationChanged(const std::string& space) override;
  void OnAnswerChanged(const std::string& space,
                       const base::DictValue& answer) override;
  void OnAvailabilityChanged() override;

  void HandleGetAgents(const base::ListValue& args);
  void HandleGetSteps(const base::ListValue& args);
  void HandleStart(const base::ListValue& args);
  void HandleSetProfile(const base::ListValue& args);
  void HandleSetMode(const base::ListValue& args);
  void HandleSetChoice(const base::ListValue& args);
  void HandlePause(const base::ListValue& args);
  void HandleSee(const base::ListValue& args);
  void HandleSeeAll(const base::ListValue& args);
  void HandleAnswer(const base::ListValue& args);
  void HandleOpenRun(const base::ListValue& args);
  void HandleOpenSettings(const base::ListValue& args);
  void HandleGoToSpace(const base::ListValue& args);
  void HandleGetTabToGive(const base::ListValue& args);

  // Returns why the person can't give `tab` to the agent of the space, or an
  // empty string if they can.
  std::u16string WhyNotGive(tabs::TabInterface* tab);
  void OnTabOffered();

  // The agent profile that the space uses. It's null for the one that only
  // uses the space, if it doesn't exist yet. `id` is what the page calls it.
  struct UsedProfile {
    raw_ptr<const AgentProfile> profile;
    std::string id;
  };
  UsedProfile GetUsedProfile();
  // Returns what runs the agent if the person hasn't changed it here.
  AgentChoice GetUsualChoice();
  // Returns `choice`, or another one if its program can't use the browser.
  AgentChoice GetAble(const AgentChoice& choice);
  // Returns what the space remembers, or null.
  const base::DictValue* GetInSpace();
  // Changes something of it.
  void SetInSpace(std::string_view key, std::optional<base::Value> value);

  base::DictValue GetState();
  // What the agent of the space is doing, or none if it isn't doing anything.
  base::Value DescribeLiveTask();
  base::DictValue DescribeQuestionOf(Agent& agent,
                                     const AgentQuestion& question);
  // The one that the space uses.
  AgentMode GetMode();
  base::ListValue DescribeProfiles(bool is_supervised);
  base::ListValue DescribeOthers();
  void SendState();

  // Returns the question with the id `id`, with the file that the person has
  // chosen for it, if it's the one of the agent of the space.
  std::optional<AgentQuestion> FindQuestion(int id);
  void ChooseFileFor(int question);

  // All of these return null if the window is going away.
  BrowserWindowInterface* GetBrowser();
  AiService* GetService();
  Conversation* GetConversation();
  // Null if agents can't be used too.
  AgentsService* GetAgents();
  AgentsPresence* GetPresence();
  // Returns the one of the space, or null if it hasn't used the browser.
  Agent* GetAgent();

  std::string space_;
  // What the page knows.
  base::DictValue sent_;
  // The id of a question, and the file that the person has chosen for it.
  std::pair<int, base::FilePath> chosen_file_;
  base::ScopedObservation<AiService, AiService::Observer> service_observation_{
      this};
  base::CallbackListSubscription agents_subscription_;
  base::CallbackListSubscription offered_subscription_;
  base::CallbackListSubscription spaces_subscription_;
  base::WeakPtrFactory<AiAgentsHandler> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_AGENTS_HANDLER_H_
