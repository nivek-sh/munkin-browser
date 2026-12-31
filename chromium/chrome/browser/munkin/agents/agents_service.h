// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENTS_SERVICE_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENTS_SERVICE_H_

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/feature_list.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/time/time.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/named_mojo_ipc_server/named_mojo_ipc_server.h"
#include "mojo/public/cpp/bindings/pending_remote.h"

class Profile;

namespace content {
class WebContents;
}  // namespace content

namespace munkin {

class Agent;
class AgentPage;

// To turn them off for good, whatever the settings say.
BASE_DECLARE_FEATURE(kMunkinAgents);

// Lets the AI programs that the person has chosen use a profile of the browser.
// It starts to listen when there is one, and agents are on.
class AgentsService : public KeyedService, public mojom::AgentDoor {
 public:
  explicit AgentsService(Profile* profile);
  AgentsService(const AgentsService&) = delete;
  AgentsService& operator=(const AgentsService&) = delete;
  ~AgentsService() override;

  base::WeakPtr<AgentsService> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

  Profile* profile() { return &*profile_; }
  AgentSettings& settings() { return settings_; }
  AgentLog& log() { return log_; }
  // Deletes what the agents have done from `begin` until before `end`. It does
  // it even if the browser closes.
  void DeleteHistory(base::Time begin, base::Time end);

  // How much the agents of a program have insisted.
  AgentPatience& GetPatience(const std::string& program) {
    return patience_[program];
  }

  // What the agents ask the person, the oldest first. They are gone after any
  // change.
  struct Question {
    raw_ptr<Agent> agent;
    raw_ptr<const AgentQuestion> question;
  };
  std::vector<Question> GetQuestions() const;
  // The person has answered the question with the id `id`, if it's still there.
  void Reply(int id, AgentReply reply, const base::FilePath& file = {});
  // Agents call it when they have another question, or none.
  void OnQuestionsChanged();

  // Who looks at what the agents ask for before the person, in the mode for it.
  // Without anyone, the person gets everything.
  using Reviewer =
      base::RepeatingCallback<void(const Agent&,
                                   const AgentQuestion&,
                                   base::OnceCallback<void(bool is_allowed)>)>;
  void SetReviewer(Reviewer reviewer) { reviewer_ = std::move(reviewer); }
  void Review(const Agent& agent,
              const AgentQuestion& question,
              base::OnceCallback<void(bool is_allowed)> callback);

  // The programs that are using it, and the ones that have just closed.
  const std::vector<std::unique_ptr<Agent>>& agents() const { return agents_; }

  // Returns the one of the program with the id `program`, or null.
  Agent* FindAgent(const std::string& program) const;
  // Returns the page that was in the tab where `contents` are now, and its
  // agent. Both are null if there's none.
  struct GivenPage {
    raw_ptr<Agent> agent;
    raw_ptr<AgentPage> page;
  };
  GivenPage FindGivenPage(content::WebContents* contents) const;
  // Whether there can be another one.
  bool HasRoom() const;
  // Lets in a program that Munkin runs, without the bridge. The remote is null
  // if it can't be.
  mojo::PendingRemote<mojom::AgentHost> ConnectOwn(const std::string& program);
  // Takes it away from the settings, and lets go of what it was using.
  void RemoveOwn(const std::string& program);

  // They call it when they do something, or their pages change.
  void OnActivity();
  // Runs `callback` a bit after it, and after what RegisterChanged() tells.
  base::CallbackListSubscription RegisterActivity(
      base::RepeatingClosure callback);
  // Lets go of the ones whose program closed a while ago, unless the person is
  // watching them.
  void ForgetGone();

  // Runs `callback` when the settings, the agents or their questions change.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

  // mojom::AgentDoor:
  void Connect(const std::string& version,
               const std::string& key,
               const std::string& profile,
               const std::string& client,
               mojo::PendingRemote<mojom::AgentProgram> asker,
               ConnectCallback callback) override;

  // KeyedService:
  void Shutdown() override;

 private:
  // Listens if it has to, and lets go of the agents that can't be here
  // anymore.
  void OnSettingsChanged();
  // Lets go of all the agents, for good.
  void Stop();
  // Returns it for its program.
  mojo::PendingRemote<mojom::AgentHost> Bind(Agent* agent);
  // The same for one that has come through the bridge.
  void Answer(Agent* agent, ConnectCallback callback);
  void OnDisconnected(Agent* agent);
  // Lets go of the agents that `is_gone` returns true for. Returns whether
  // there was any.
  bool Forget(base::FunctionRef<bool(const Agent&)> is_gone);
  void OnChanged();

  const raw_ref<Profile> profile_;
  AgentSettings settings_;
  AgentLog log_;
  std::unique_ptr<named_mojo_ipc_server::NamedMojoIpcServer<mojom::AgentDoor>>
      server_;
  // By the id of the program.
  std::map<std::string, AgentPatience> patience_;
  std::vector<std::unique_ptr<Agent>> agents_;
  Reviewer reviewer_;
  base::RepeatingClosureList changed_callbacks_;
  base::RepeatingClosureList activity_callbacks_;
  bool has_activity_ = false;
  base::CallbackListSubscription settings_subscription_;
  base::CallbackListSubscription spaces_subscription_;
  base::CallbackListSubscription terminating_subscription_;
  base::WeakPtrFactory<AgentsService> weak_factory_{this};
};

class AgentsServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns null for incognito and guest profiles, and when agents are off.
  static AgentsService* GetForProfile(Profile* profile);
  static AgentsServiceFactory* GetInstance();

 private:
  friend class base::NoDestructor<AgentsServiceFactory>;
  AgentsServiceFactory();
  ~AgentsServiceFactory() override;

  // ProfileKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
  bool ServiceIsCreatedWithBrowserContext() const override;
  bool ServiceIsNULLWhileTesting() const override;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENTS_SERVICE_H_
