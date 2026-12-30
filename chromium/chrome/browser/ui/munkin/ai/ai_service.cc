// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_service.h"

#include <algorithm>
#include <utility>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/ai/agent_process.h"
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
// Antigravity takes 3 seconds, but sometimes it gets stuck and tells nothing.
// Asking it again is faster than waiting.
constexpr base::TimeDelta kMaxTimeForFirstTry = base::Seconds(6);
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
  ModelsRequest(const AgentChoice& choice,
                const base::FilePath& path,
                const base::FilePath& directory,
                base::OnceCallback<void(ModelsRequest*)> on_done)
      : choice_(choice),
        second_try_(GetModelsLaunch(choice.program, path, directory)),
        on_done_(std::move(on_done)) {
    if (second_try_) {
      Launch(*second_try_, kMaxTimeForFirstTry);
      return;
    }
    AgentLaunch launch =
        GetConversationLaunch(choice, path, directory, GetAiInstructions());
    protocol_ =
        AgentProtocol::Create(choice, launch.directory, GetAiInstructions());
    Launch(std::move(launch), kMaxTimeForModels);
    protocol_->Start(/*only_models=*/true);
    process_->Write(protocol_->TakeLines());
  }

  ~ModelsRequest() { AgentProcess::CloseSoon(std::move(process_)); }

  const AgentChoice& choice() const { return choice_; }
  std::vector<AgentModel> TakeModels() { return std::move(models_); }
  std::string GetConversation() const {
    return protocol_ ? protocol_->conversation() : std::string();
  }
  std::vector<ModelsCallback>& callbacks() { return callbacks_; }

 private:
  void Launch(AgentLaunch launch, base::TimeDelta max_time) {
    process_ = std::make_unique<AgentProcess>(
        std::move(launch),
        base::BindRepeating(&ModelsRequest::OnLine, base::Unretained(this)),
        base::BindOnce(&ModelsRequest::OnExit, base::Unretained(this)));
    timer_.Start(FROM_HERE, max_time, this, &ModelsRequest::Finish);
  }
  void OnLine(const std::string& line) {
    if (!protocol_) {
      lines_.push_back(line);
      return;
    }
    protocol_->Read(line);
    process_->Write(protocol_->TakeLines());
    MergeModels(models_, protocol_->TakeModels());
    const bool has_failed =
        std::ranges::any_of(protocol_->TakeEvents(), [](const auto& event) {
          return event.type != AgentEvent::Type::kText;
        });
    const bool is_complete =
        !models_.empty() &&
        (choice_.program != AgentProgram::kOpenCode || protocol_->is_ready());
    if (has_failed || is_complete) {
      Finish();
    }
  }
  void OnExit() {
    if (!protocol_) {
      models_ = ParseModelList(lines_);
    }
    Finish();
  }
  void Finish() {
    if (models_.empty() && second_try_) {
      AgentProcess::CloseSoon(std::move(process_));
      lines_.clear();
      Launch(*std::exchange(second_try_, std::nullopt), kMaxTimeForModels);
      return;
    }
    // It destroys this.
    if (on_done_) {
      std::move(on_done_).Run(this);
    }
  }

  const AgentChoice choice_;
  // Only for the programs that have a command to tell their models.
  std::optional<AgentLaunch> second_try_;
  base::OnceCallback<void(ModelsRequest*)> on_done_;
  std::vector<ModelsCallback> callbacks_;
  std::unique_ptr<AgentProtocol> protocol_;
  std::unique_ptr<AgentProcess> process_;
  std::vector<std::string> lines_;
  std::vector<AgentModel> models_;
  base::OneShotTimer timer_;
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

void AiService::GetModels(const AgentChoice& choice, ModelsCallback callback) {
  const auto known = models_.find(choice.program);
  if (known != models_.end() &&
      (choice.program != AgentProgram::kOpenCode || choice.model.empty() ||
       models_with_efforts_.contains(choice.model))) {
    std::move(callback).Run(known->second);
    return;
  }
  const base::FilePath path = GetPath(choice.program);
  if (path.empty()) {
    std::move(callback).Run({});
    return;
  }
  for (const auto& request : models_requests_) {
    if (request->choice().program == choice.program &&
        request->choice().model == choice.model) {
      request->callbacks().push_back(std::move(callback));
      return;
    }
  }
  auto request = std::make_unique<ModelsRequest>(
      choice, path, directory_,
      base::BindOnce(&AiService::OnModelsRequested, base::Unretained(this)));
  request->callbacks().push_back(std::move(callback));
  models_requests_.insert(std::move(request));
}

void AiService::AddModels(const AgentChoice& choice,
                          std::vector<AgentModel> models) {
  if (models.empty()) {
    return;
  }
  MergeModels(models_[choice.program], std::move(models));
  models_with_efforts_.insert(choice.model);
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
  ScopedDictPrefUpdate(pref_registrar_.prefs(), kAiLeftoversPref)
      ->Remove(conversation);
  // After the program has closed, and it goes away on its own.
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](AgentLaunch launch) {
            auto process = std::make_unique<AgentProcess>(
                std::move(launch), base::DoNothing(), base::DoNothing());
            base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
                FROM_HERE,
                base::BindOnce([](std::unique_ptr<AgentProcess>) {},
                               std::move(process)),
                kMaxTimeToCleanUp);
          },
          std::move(*launch)),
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
  AddModels(done->choice(), done->TakeModels());
  CleanUp(done->choice().program, done->GetConversation());
  const std::vector<AgentModel> models = models_[done->choice().program];
  if (models.empty()) {
    // To try again the next time.
    models_.erase(done->choice().program);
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
  registry->RegisterDictionaryPref(kAiLeftoversPref);
  registry->RegisterIntegerPref(kAiColumnWidthPref, kDefaultColumnWidth);
}

bool AiServiceFactory::ServiceIsNULLWhileTesting() const {
  return true;
}

}  // namespace munkin
