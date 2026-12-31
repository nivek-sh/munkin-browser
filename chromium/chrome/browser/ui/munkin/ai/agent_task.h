// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AGENT_TASK_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AGENT_TASK_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "chrome/common/munkin/agent_mode.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "components/tabs/public/tab_interface.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace munkin {

class Agent;
class AgentsService;

// Lets a program that Munkin runs use the browser, and knows what it does there
// for the person. When this goes away, so does what it was using.
class AgentTask {
 public:
  // The program and its profile come in here with their usual limits. If it
  // can't be, it returns the id of the error for the page. `on_changed` runs a
  // bit after it does something.
  static base::expected<std::unique_ptr<AgentTask>, std::string_view> Create(
      AgentsService* service,
      AgentProgram program,
      const std::string& profile,
      AgentMode mode,
      base::RepeatingClosure on_changed);
  AgentTask(const AgentTask&) = delete;
  AgentTask& operator=(const AgentTask&) = delete;
  ~AgentTask();

  // The tools of the browser, for AgentProtocol::Create().
  static base::ListValue GetTools();

  const std::string& profile() const { return profile_; }
  // The one of the bridge.
  const std::string& key() const { return key_; }
  void SetMode(AgentMode mode);
  // Returns null until it uses the browser.
  Agent* GetAgent() const;

  // The person has asked for something else, or it has finished with it.
  void Begin();
  void End();
  // The person gives it `tab` for it. It has it as soon as it uses the browser,
  // and until it finishes.
  void Give(tabs::TabHandle tab);

  // Does it for a program that doesn't use the bridge.
  void CallTool(
      AgentToolCall call,
      base::OnceCallback<void(const base::Value& id,
                              const AgentToolResult& result)> callback);

  // What it has done since the last time that it began, as in the history.
  const std::vector<AgentLogEntry>& entries() const { return entries_; }
  // It doesn't need the agent to understand it later.
  base::DictValue Describe() const;

 private:
  AgentTask(AgentsService* service,
            std::string id,
            std::string key,
            const std::string& profile,
            base::RepeatingClosure on_changed);

  void OnLogged(const AgentLogEntry& entry);
  void GiveTab();

  const raw_ref<AgentsService> service_;
  // The one of the program in the settings.
  const std::string id_;
  const std::string key_;
  const std::string profile_;
  std::string profile_name_;
  mojo::Remote<mojom::AgentHost> host_;

  base::Time start_;
  base::Time end_;
  std::vector<AgentLogEntry> entries_;

  // What the agent doesn't have yet.
  tabs::TabHandle given_tab_ = tabs::TabHandle::Null();

  base::CallbackListSubscription agents_subscription_;
  base::CallbackListSubscription log_subscription_;
  base::CallbackListSubscription activity_subscription_;
  base::WeakPtrFactory<AgentTask> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AGENT_TASK_H_
