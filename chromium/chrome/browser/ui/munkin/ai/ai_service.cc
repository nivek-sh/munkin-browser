// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_service.h"

#include <algorithm>
#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/hash/sha1.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/program_setup.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/ai/agent_process.h"
#include "chrome/browser/ui/munkin/ai/agent_reviewer.h"
#include "chrome/browser/ui/munkin/ai/agent_task.h"
#include "chrome/browser/ui/munkin/ai/ai_prefs.h"
#include "chrome/browser/ui/munkin/ai/conversation.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/grit/generated_resources.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "ui/base/l10n/l10n_util.h"

namespace munkin {

namespace {

constexpr base::FilePath::CharType kDirectory[] =
    FILE_PATH_LITERAL("Munkin AI");
constexpr base::FilePath::CharType kConversationsFile[] =
    FILE_PATH_LITERAL("conversations.json");
constexpr size_t kMaxFileSize = 64 * 1024 * 1024;
constexpr base::TimeDelta kMaxTimeForModels = base::Seconds(20);
// Antigravity takes 2 seconds, but sometimes it waits for its server much
// longer. Asking it again is faster.
constexpr base::TimeDelta kMaxTimeForFirstTry = base::Seconds(6);
constexpr base::TimeDelta kTimeBetweenTries = base::Milliseconds(500);
constexpr base::TimeDelta kMaxTimeToCleanUp = base::Seconds(20);
constexpr int kDefaultColumnWidth = 340;

std::map<AgentProgram, base::FilePath> FindPrograms() {
  std::map<AgentProgram, base::FilePath> programs;
  for (const AgentProgram program : kAgentPrograms) {
    if (base::FilePath path = FindProgram(program); !path.empty()) {
      programs[program] = std::move(path);
    }
  }
  return programs;
}

std::optional<base::DictValue> ReadConversations(const base::FilePath& path) {
  std::string json;
  return base::ReadFileToStringWithMaxSize(path, &json, kMaxFileSize)
             ? base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC)
             : std::nullopt;
}

}  // namespace

// Runs a program only to know its models.
class AiService::ModelsRequest {
 public:
  ModelsRequest(AgentProgram program,
                const base::FilePath& path,
                const base::FilePath& directory,
                base::OnceCallback<void(ModelsRequest*)> on_done)
      : program_(program),
        path_(path),
        directory_(directory),
        on_done_(std::move(on_done)) {
    Start(program == AgentProgram::kAntigravity ? kMaxTimeForFirstTry
                                                : kMaxTimeForModels);
  }

  ~ModelsRequest() {
    if (process_) {
      AgentProcess::CloseSoon(std::move(process_));
    }
  }

  AgentProgram program() const { return program_; }
  // Whether the program has told everything about them.
  bool is_complete() const { return !models_.empty() && protocol_->is_ready(); }
  std::vector<AgentModel> TakeModels() { return std::move(models_); }
  const std::string& GetConversation() const {
    return protocol_->conversation();
  }
  std::vector<ModelsCallback>& callbacks() { return callbacks_; }

 private:
  void Start(base::TimeDelta max_time) {
    launches_ =
        GetModelsLaunches(program_, path_, directory_, GetAiInstructions());
    next_launch_ = 0;
    protocol_ = AgentProtocol::CreateForModels(program_, launches_[0].directory,
                                               GetAiInstructions());
    protocol_->Start(/*only_models=*/true);
    timer_.Start(FROM_HERE, max_time, this, &ModelsRequest::OnTimeout);
    Launch();
  }
  void Launch() {
    process_ = std::make_unique<AgentProcess>(
        launches_[next_launch_++],
        base::BindRepeating(&ModelsRequest::OnLine, base::Unretained(this)),
        base::BindOnce(&ModelsRequest::OnExit, base::Unretained(this)));
    process_->Write(protocol_->TakeLines());
  }
  void OnExit() {
    if (launches_.size() == 1) {
      Finish();
      return;
    }
    AgentProcess::CloseSoon(std::move(process_));
    if (next_launch_ < launches_.size()) {
      Launch();
      return;
    }
    // It isn't ready yet.
    next_launch_ = 0;
    pause_.Start(FROM_HERE, kTimeBetweenTries, this, &ModelsRequest::Launch);
  }
  void OnLine(const std::string& line) {
    protocol_->Read(line);
    process_->Write(protocol_->TakeLines());
    MergeModels(models_, protocol_->TakeModels());
    const bool has_failed =
        std::ranges::any_of(protocol_->TakeEvents(), [](const auto& event) {
          return event.type != AgentEvent::Type::kText;
        });
    if (has_failed || is_complete()) {
      Finish();
    }
  }
  void OnTimeout() {
    if (!models_.empty() || program_ != AgentProgram::kAntigravity ||
        std::exchange(has_tried_again_, true)) {
      Finish();
      return;
    }
    AgentProcess::CloseSoon(std::move(process_));
    Start(kMaxTimeForModels);
  }
  void Finish() {
    timer_.Stop();
    // It destroys this.
    if (on_done_) {
      std::move(on_done_).Run(this);
    }
  }

  const AgentProgram program_;
  const base::FilePath path_;
  const base::FilePath directory_;
  base::OnceCallback<void(ModelsRequest*)> on_done_;
  std::vector<ModelsCallback> callbacks_;
  std::unique_ptr<AgentProtocol> protocol_;
  std::vector<AgentLaunch> launches_;
  size_t next_launch_ = 0;
  std::unique_ptr<AgentProcess> process_;
  std::vector<AgentModel> models_;
  bool has_tried_again_ = false;
  base::OneShotTimer timer_;
  base::OneShotTimer pause_;
};

AiService::AiService(Profile* profile)
    : profile_(*profile),
      directory_(profile->GetPath().Append(kDirectory)),
      writer_(
          directory_.Append(kConversationsFile),
          base::ThreadPool::CreateSequencedTaskRunner(
              {base::MayBlock(), base::TaskShutdownBehavior::BLOCK_SHUTDOWN})) {
  pref_registrar_.Init(profile->GetPrefs());
  pref_registrar_.Add(kAiPref,
                      base::BindRepeating(
                          [](AiService* service) {
                            for (Observer& observer : service->observers_) {
                              observer.OnAvailabilityChanged();
                            }
                          },
                          base::Unretained(this)));
  for (const auto [id, list] : profile->GetPrefs()->GetDict(kAiModelsPref)) {
    const std::optional<AgentProgram> program = GetProgramFromId(id);
    if (program && list.is_list()) {
      models_[*program] = AgentModel::FromList(list.GetList());
    }
  }
  reviewer_ = std::make_unique<AgentReviewer>(this);
  if (AgentsService* const agents = GetAgents()) {
    // Until Shutdown().
    agents->SetReviewer(
        base::BindRepeating(&AiService::Review, base::Unretained(this)));
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&FindPrograms),
      base::BindOnce(&AiService::OnProgramsFound, weak_factory_.GetWeakPtr()));
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&ReadConversations, writer_.path()),
      base::BindOnce(&AiService::OnLoaded, weak_factory_.GetWeakPtr()));
}

AiService::~AiService() = default;

void AiService::Review(const Agent& agent,
                       const AgentQuestion& question,
                       base::OnceCallback<void(bool is_allowed)> callback) {
  std::vector<std::string> requests;
  for (const auto& [space, conversation] : GetLiveTasks()) {
    if (conversation->task() && conversation->task()->GetAgent() == &agent) {
      requests = conversation->GetRequests();
    }
  }
  const AuthorizedProgram* const program =
      GetAgents()->settings().FindProgram(agent.program());
  reviewer_->Review(agent, program ? program->kind : std::string(),
                    std::move(requests), question, std::move(callback));
}

void AiService::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void AiService::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

bool AiService::IsAvailable() const {
  return !programs_.empty() && pref_registrar_.prefs()->GetBoolean(kAiPref);
}

std::vector<AgentProgram> AiService::GetPrograms() const {
  std::vector<AgentProgram> programs;
  for (const auto& [program, path] : programs_) {
    programs.push_back(program);
  }
  return programs;
}

base::FilePath AiService::GetPath(AgentProgram program) const {
  const auto path = programs_.find(program);
  return path == programs_.end() ? base::FilePath() : path->second;
}

const base::FilePath& AiService::GetProgramsDirectory() const {
  return directory_;
}

AgentsService* AiService::GetAgents() const {
  return AgentsServiceFactory::GetForProfile(&*profile_);
}

base::FilePath AiService::GetBridge() const {
  return GetBridgePath();
}

base::FilePath AiService::GetTasksDirectory(const std::string& space) const {
  return directory_.Append(FILE_PATH_LITERAL("Tasks"))
      .AppendASCII(base::HexEncode(base::SHA1HashString(space)).substr(0, 16));
}

std::string AiService::GetSpaceProfile(const std::string& space) {
  AgentsService* const agents = GetAgents();
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(&*profile_);
  const std::optional<size_t> index =
      spaces ? spaces->GetIndex(space) : std::nullopt;
  return agents && agents->settings().is_on() && index
             ? agents->settings().AddSpaceProfile(
                   space, l10n_util::GetStringFUTF8(
                              IDS_MUNKIN_AGENTS_TASK_SPACE_PROFILE,
                              spaces->GetDisplayName(*index)))
             : std::string();
}

std::string AiService::GetAgentProfileName(const std::string& id) const {
  AgentsService* const agents = GetAgents();
  const AgentProfile* const profile =
      agents ? agents->settings().FindProfile(id) : nullptr;
  return profile ? profile->name : std::string();
}

std::vector<std::pair<std::string, Conversation*>> AiService::GetLiveTasks()
    const {
  std::vector<std::pair<std::string, Conversation*>> tasks;
  for (const auto& [space, conversation] : conversations_) {
    if (conversation->HasLiveTask()) {
      tasks.emplace_back(space, conversation.get());
    }
  }
  return tasks;
}

AgentChoice AiService::GetDefaultChoice() const {
  return GetAvailable(
      AgentChoice::FromValue(pref_registrar_.prefs()->GetDict(kAiChoicePref))
          .value_or(AgentChoice()));
}

void AiService::SetDefaultChoice(const AgentChoice& choice) {
  pref_registrar_.prefs()->SetDict(kAiChoicePref, choice.ToValue());
}

AgentChoice AiService::GetAvailable(const AgentChoice& choice) const {
  if (programs_.empty() || programs_.contains(choice.program)) {
    return choice;
  }
  return {.program = programs_.begin()->first};
}

void AiService::GetModels(AgentProgram program, ModelsCallback callback) {
  const base::FilePath path = GetPath(program);
  if (path.empty()) {
    std::move(callback).Run({});
    return;
  }
  // The ones of the last time are good while the program tells them again.
  const std::vector<AgentModel> known = models_[program];
  auto request =
      std::ranges::find(models_requests_, program,
                        [](const auto& request) { return request->program(); });
  if (request == models_requests_.end() &&
      !programs_with_new_models_.contains(program)) {
    request = models_requests_
                  .insert(std::make_unique<ModelsRequest>(
                      program, path, directory_,
                      base::BindOnce(&AiService::OnModelsRequested,
                                     base::Unretained(this))))
                  .first;
  }
  if (known.empty() && request != models_requests_.end()) {
    (*request)->callbacks().push_back(std::move(callback));
  } else {
    std::move(callback).Run(known);
  }
}

void AiService::AddModels(AgentProgram program,
                          std::vector<AgentModel> models) {
  MergeModels(models_[program], std::move(models));
}

Conversation& AiService::GetConversation(const std::string& space) {
  std::unique_ptr<Conversation>& conversation = conversations_[space];
  if (!conversation) {
    conversation = std::make_unique<Conversation>(this, space);
  }
  return *conversation;
}

void AiService::SetNeedsCleanUp(AgentProgram program,
                                const std::string& conversation) {
  if (GetCleanUpLaunch(program, conversation, GetPath(program), directory_)) {
    ScopedDictPrefUpdate(pref_registrar_.prefs(), kAiLeftoversPref)
        ->Set(conversation, GetProgramId(program));
  }
}

void AiService::CleanUp(AgentProgram program, const std::string& conversation) {
  std::optional<AgentLaunch> launch =
      GetCleanUpLaunch(program, conversation, GetPath(program), directory_);
  if (!launch) {
    return;
  }
  // If the browser closes before, it's deleted the next time.
  SetNeedsCleanUp(program, conversation);
  // After the program has closed, and it goes away on its own.
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<AiService> service, const std::string& conversation,
             AgentLaunch launch) {
            if (!service || !service->pref_registrar_.prefs()) {
              return;
            }
            ScopedDictPrefUpdate(service->pref_registrar_.prefs(),
                                 kAiLeftoversPref)
                ->Remove(conversation);
            auto process = std::make_unique<AgentProcess>(
                std::move(launch), base::DoNothing(), base::DoNothing());
            base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
                FROM_HERE,
                base::BindOnce([](std::unique_ptr<AgentProcess>) {},
                               std::move(process)),
                kMaxTimeToCleanUp);
          },
          weak_factory_.GetWeakPtr(), conversation, std::move(*launch)),
      base::Seconds(5));
}

void AiService::NotifyConversationChanged(const std::string& space) {
  writer_.ScheduleWrite(this);
  for (Observer& observer : observers_) {
    observer.OnConversationChanged(space);
  }
}

void AiService::NotifyAnswerChanged(const std::string& space,
                                    const base::DictValue& answer) {
  for (Observer& observer : observers_) {
    observer.OnAnswerChanged(space, answer);
  }
}

void AiService::Shutdown() {
  if (writer_.HasPendingWrite()) {
    writer_.DoScheduledWrite();
  }
  if (AgentsService* const agents = GetAgents()) {
    agents->SetReviewer({});
  }
  reviewer_.reset();
  models_requests_.clear();
  conversations_.clear();
  pref_registrar_.Reset();
}

void AiService::OnProgramsFound(Programs programs) {
  programs_ = std::move(programs);
  // The ones that were open when the browser closed.
  const base::DictValue leftovers =
      pref_registrar_.prefs()->GetDict(kAiLeftoversPref).Clone();
  for (const auto [conversation, program] : leftovers) {
    if (const auto found = GetProgramFromId(
            program.is_string() ? program.GetString() : std::string())) {
      CleanUp(*found, conversation);
    }
  }
  for (Observer& observer : observers_) {
    observer.OnAvailabilityChanged();
  }
}

void AiService::OnLoaded(std::optional<base::DictValue> conversations) {
  if (!conversations) {
    return;
  }
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(&*profile_);
  for (auto [space, messages] : *conversations) {
    if (messages.is_list() && (!spaces || spaces->GetIndex(space))) {
      GetConversation(space).Load(std::move(messages).TakeList());
    }
  }
}

void AiService::OnModelsRequested(ModelsRequest* request) {
  const auto found = models_requests_.find(request);
  std::unique_ptr<ModelsRequest> done =
      std::move(models_requests_.extract(found).value());
  const AgentProgram program = done->program();
  CleanUp(program, done->GetConversation());
  if (done->is_complete()) {
    models_[program] = done->TakeModels();
    programs_with_new_models_.insert(program);
  } else {
    AddModels(program, done->TakeModels());
  }
  const std::vector<AgentModel> models = models_[program];
  if (!models.empty()) {
    base::ListValue list;
    for (const AgentModel& model : models) {
      list.Append(model.ToValue());
    }
    ScopedDictPrefUpdate(pref_registrar_.prefs(), kAiModelsPref)
        ->Set(GetProgramId(program), std::move(list));
  }
  for (ModelsCallback& callback : done->callbacks()) {
    std::move(callback).Run(models);
  }
}

std::optional<std::string> AiService::SerializeData() {
  // The ones of the spaces that don't exist anymore go away.
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(&*profile_);
  base::DictValue data;
  for (const auto& [space, conversation] : conversations_) {
    if (!conversation->is_empty() && (!spaces || spaces->GetIndex(space))) {
      data.Set(space, conversation->messages().Clone());
    }
  }
  return base::WriteJson(data);
}

std::u16string DescribeEffort(const std::string& effort) {
  static constexpr std::pair<std::string_view, int> kNames[] = {
      {"none", IDS_MUNKIN_AI_EFFORT_NONE},
      {"minimal", IDS_MUNKIN_AI_EFFORT_MINIMAL},
      {"low", IDS_MUNKIN_AI_EFFORT_LOW},
      {"medium", IDS_MUNKIN_AI_EFFORT_MEDIUM},
      {"high", IDS_MUNKIN_AI_EFFORT_HIGH},
      {"xhigh", IDS_MUNKIN_AI_EFFORT_XHIGH},
      {"max", IDS_MUNKIN_AI_EFFORT_MAX}};
  for (const auto& [id, name] : kNames) {
    if (id == effort) {
      return l10n_util::GetStringUTF16(name);
    }
  }
  return base::UTF8ToUTF16(effort);
}

// static
AiService* AiServiceFactory::GetForProfile(Profile* profile) {
  return static_cast<AiService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
AiServiceFactory* AiServiceFactory::GetInstance() {
  static base::NoDestructor<AiServiceFactory> instance;
  return instance.get();
}

AiServiceFactory::AiServiceFactory()
    : ProfileKeyedServiceFactory("MunkinAiService") {
  DependsOn(SpacesServiceFactory::GetInstance());
  // Its conversations let go of their agents when they go away.
  DependsOn(AgentsServiceFactory::GetInstance());
}

AiServiceFactory::~AiServiceFactory() = default;

std::unique_ptr<KeyedService>
AiServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return std::make_unique<AiService>(Profile::FromBrowserContext(context));
}

void AiServiceFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterBooleanPref(kAiPref, true);
  registry->RegisterDictionaryPref(kAiChoicePref);
  registry->RegisterDictionaryPref(kAiAgentModePref);
  registry->RegisterDictionaryPref(kAiModelsPref);
  registry->RegisterDictionaryPref(kAiLeftoversPref);
  registry->RegisterIntegerPref(kAiColumnWidthPref, kDefaultColumnWidth);
}

bool AiServiceFactory::ServiceIsNULLWhileTesting() const {
  return true;
}

}  // namespace munkin
