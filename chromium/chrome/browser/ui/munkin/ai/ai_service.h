// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_SERVICE_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_SERVICE_H_

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/unique_ptr_adapters.h"
#include "base/files/file_path.h"
#include "base/files/important_file_writer.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/prefs/pref_change_registrar.h"

class Profile;

namespace munkin {

class Agent;
class AgentReviewer;
class AgentsService;
class Conversation;
struct AgentQuestion;

// Has the conversations of a profile, and knows which programs can answer.
class AiService : public KeyedService,
                  public base::ImportantFileWriter::DataSerializer {
 public:
  class Observer : public base::CheckedObserver {
   public:
    virtual void OnConversationChanged(const std::string& space) {}
    // Only the text of the last answer.
    virtual void OnAnswerChanged(const std::string& space,
                                 const base::DictValue& answer) {}
    // The programs, or whether they can be used.
    virtual void OnAvailabilityChanged() {}
  };

  explicit AiService(Profile* profile);
  AiService(const AiService&) = delete;
  AiService& operator=(const AiService&) = delete;
  ~AiService() override;

  void AddObserver(Observer* observer);
  void RemoveObserver(Observer* observer);

  // Whether it's on, and there's some program that can answer.
  bool IsAvailable() const;
  // The programs that are installed, in order.
  std::vector<AgentProgram> GetPrograms() const;
  // Returns an empty path if it isn't installed.
  base::FilePath GetPath(AgentProgram program) const;
  // The programs run in folders inside this one.
  const base::FilePath& GetProgramsDirectory() const;

  // What the programs need to use the browser. The first one is null if agents
  // can't be used.
  AgentsService* GetAgents() const;
  base::FilePath GetBridge() const;
  // The ones that do something in `space` run in folders inside this one.
  base::FilePath GetTasksDirectory(const std::string& space) const;
  // Returns the id of the agent profile that only uses `space`, or an empty
  // string if there can't be one.
  std::string GetSpaceProfile(const std::string& space);
  // Returns an empty string if it doesn't exist.
  std::string GetAgentProfileName(const std::string& id) const;
  // The ones of the spaces where the AI does something in the browser now.
  std::vector<std::pair<std::string, Conversation*>> GetLiveTasks() const;

  AgentChoice GetDefaultChoice() const;
  void SetDefaultChoice(const AgentChoice& choice);
  // Returns `choice`, or another one if its program isn't installed.
  AgentChoice GetAvailable(const AgentChoice& choice) const;

  // Runs `callback` with the models of `program`. They may be the ones of the
  // last time, and there are none if it has never told them.
  using ModelsCallback =
      base::OnceCallback<void(const std::vector<AgentModel>&)>;
  void GetModels(AgentProgram program, ModelsCallback callback);
  // Keeps the ones that a program has told in a conversation.
  void AddModels(AgentProgram program, std::vector<AgentModel> models);

  // Returns the one of the space with the id `space`.
  Conversation& GetConversation(const std::string& space);

  // Some programs keep a copy of the conversations. The first one remembers to
  // delete it, even if the browser closes before the second one does it.
  void SetNeedsCleanUp(AgentProgram program, const std::string& conversation);
  void CleanUp(AgentProgram program, const std::string& conversation);

  void NotifyConversationChanged(const std::string& space);
  void NotifyAnswerChanged(const std::string& space,
                           const base::DictValue& answer);

  // KeyedService:
  void Shutdown() override;

 private:
  class ModelsRequest;

  using Programs = std::map<AgentProgram, base::FilePath>;
  void OnProgramsFound(Programs programs);
  void OnLoaded(std::optional<base::DictValue> conversations);
  void OnModelsRequested(ModelsRequest* request);
  // Looks at what `agent` asks for before the person.
  void Review(const Agent& agent,
              const AgentQuestion& question,
              base::OnceCallback<void(bool is_allowed)> callback);

  // base::ImportantFileWriter::DataSerializer:
  std::optional<std::string> SerializeData() override;

  const raw_ref<Profile> profile_;
  const base::FilePath directory_;
  Programs programs_;
  std::map<AgentProgram, std::vector<AgentModel>> models_;
  // The programs that have told all their models since the browser started.
  std::set<AgentProgram> programs_with_new_models_;
  std::set<std::unique_ptr<ModelsRequest>, base::UniquePtrComparator>
      models_requests_;
  std::map<std::string, std::unique_ptr<Conversation>> conversations_;
  // Null after Shutdown().
  std::unique_ptr<AgentReviewer> reviewer_;
  base::ImportantFileWriter writer_;
  PrefChangeRegistrar pref_registrar_;
  base::ObserverList<Observer> observers_;
  base::WeakPtrFactory<AiService> weak_factory_{this};
};

// Returns the name to show of an effort, like "Low".
std::u16string DescribeEffort(const std::string& effort);

class AiServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns null for incognito and guest profiles.
  static AiService* GetForProfile(Profile* profile);
  static AiServiceFactory* GetInstance();

 private:
  friend class base::NoDestructor<AiServiceFactory>;
  AiServiceFactory();
  ~AiServiceFactory() override;

  // ProfileKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
  bool ServiceIsNULLWhileTesting() const override;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_SERVICE_H_
