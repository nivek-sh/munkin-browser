// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agents_service.h"

#include <windows.h>

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/process/process.h"
#include "base/process/process_handle.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/types/expected.h"
#include "base/uuid.h"
#include "base/win/win_util.h"
#include "chrome/browser/lifetime/termination_notification.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/common/munkin/agent_key.h"
#include "chrome/grit/generated_resources.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/version_info/version_info.h"
#include "ui/base/l10n/l10n_util.h"

namespace munkin {

namespace {

constexpr base::FilePath::CharType kDirectory[] =
    FILE_PATH_LITERAL("Munkin Agents");
constexpr size_t kMaxClientSize = 80;
// How long the pages of a program wait for it after it closes.
constexpr base::TimeDelta kTimeToComeBack = base::Minutes(1);

std::string LimitClient(const std::string& client) {
  return std::string(base::TruncateUTF8ToByteSize(client, kMaxClientSize));
}

base::FilePath GetPath(const base::Process& process) {
  wchar_t path[MAX_PATH * 4];
  DWORD size = std::size(path);
  return process.IsValid() &&
                 ::QueryFullProcessImageName(process.Handle(), 0, path, &size)
             ? base::FilePath(std::wstring_view(path, size))
             : base::FilePath();
}

// Returns the program that has opened the process with the id `bridge`.
base::FilePath FindOpener(base::ProcessId bridge) {
  const auto open = [](base::ProcessId id) {
    return base::Process::OpenWithAccess(id, PROCESS_QUERY_LIMITED_INFORMATION);
  };
  const base::Process process = open(bridge);
  return process.IsValid()
             ? GetPath(open(base::GetParentProcessId(process.Handle())))
             : base::FilePath();
}

// Only the person can open the pipe, and not from a process with less rights
// than usual, like the ones of the web pages.
std::wstring GetPipeAccess() {
  std::wstring user;
  return base::win::GetUserSidString(&user)
             ? base::StrCat({L"D:P(A;;GA;;;", user, L")S:(ML;;NWNR;;;ME)"})
             : std::wstring();
}

// What there is to start with. None of them can be in any space yet.
std::vector<AgentProfile> GetFirstProfiles() {
  const auto create = [](int name) {
    AgentProfile profile;
    profile.id = base::Uuid::GenerateRandomV4().AsLowercaseString();
    profile.name = l10n_util::GetStringUTF8(name);
    return profile;
  };
  AgentProfile only_read = create(IDS_MUNKIN_AGENTS_FIRST_READ);
  only_read.uploads = FileAccess::kNone;
  only_read.asks_to_download = false;
  only_read.asks_to_send_forms = false;
  AgentProfile only_list = create(IDS_MUNKIN_AGENTS_FIRST_LIST);
  only_list.asks_by_default = false;
  return {std::move(only_read), create(IDS_MUNKIN_AGENTS_FIRST_ASK),
          std::move(only_list)};
}

}  // namespace

BASE_FEATURE(kMunkinAgents, base::FEATURE_ENABLED_BY_DEFAULT);

AgentsService::AgentsService(Profile* profile)
    : profile_(*profile),
      settings_(profile->GetPrefs()),
      log_(profile->GetPath().Append(kDirectory), settings_.days_to_keep()) {
  if (settings_.profiles().empty()) {
    for (const AgentProfile& first : GetFirstProfiles()) {
      settings_.SaveProfile(first);
    }
  }
  if (SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(profile)) {
    spaces_subscription_ = spaces->RegisterRemoved(base::BindRepeating(
        [](AgentSettings* settings, const std::string& space,
           const std::string& heir) { settings->RemoveSpace(space); },
        base::Unretained(&settings_)));
  }
  settings_subscription_ = settings_.RegisterChanged(base::BindRepeating(
      &AgentsService::OnSettingsChanged, base::Unretained(this)));
  // Shutdown() is too late for the pages: they are in windows, and by then
  // there can't be any.
  terminating_subscription_ = browser_shutdown::AddAppTerminatingCallback(
      base::BindOnce(&AgentsService::Stop, base::Unretained(this)));
  OnSettingsChanged();
}

AgentsService::~AgentsService() = default;

base::CallbackListSubscription AgentsService::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

std::vector<AgentsService::Question> AgentsService::GetQuestions() const {
  std::vector<Question> questions;
  for (const std::unique_ptr<Agent>& agent : agents_) {
    const AgentQuestion* const question = agent->questions().pending();
    if (question && agent->is_connected() &&
        agent->order() != Agent::Order::kStop) {
      questions.push_back({agent.get(), question});
    }
  }
  std::ranges::sort(questions, {}, [](const Question& question) {
    return question.question->id;
  });
  return questions;
}

void AgentsService::Reply(int id,
                          AgentReply reply,
                          const base::FilePath& file) {
  const auto agent = std::ranges::find_if(agents_, [&](const auto& each) {
    const AgentQuestion* const question = each->questions().pending();
    return question && question->id == id;
  });
  if (agent != agents_.end()) {
    // It may not be there after it.
    (*agent)->questions().Reply(id, reply, file);
  }
}

void AgentsService::OnQuestionsChanged() {
  // Only this one changes, unless the program is paused, or isn't anymore.
  for (const std::unique_ptr<Agent>& agent : agents_) {
    agent->questions().CheckPaused();
    agent->ShareQuestion();
  }
  OnChanged();
}

void AgentsService::Review(const Agent& agent,
                           const AgentQuestion& question,
                           base::OnceCallback<void(bool is_allowed)> callback) {
  if (reviewer_) {
    reviewer_.Run(agent, question, std::move(callback));
  } else {
    std::move(callback).Run(false);
  }
}

void AgentsService::OnActivity() {
  if (has_activity_) {
    return;
  }
  has_activity_ = true;
  // Later, because it can come from the middle of something. And many things
  // happen at once.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<AgentsService> service) {
                       if (service) {
                         service->has_activity_ = false;
                         service->activity_callbacks_.Notify();
                       }
                     },
                     weak_factory_.GetWeakPtr()));
}

base::CallbackListSubscription AgentsService::RegisterActivity(
    base::RepeatingClosure callback) {
  return activity_callbacks_.Add(std::move(callback));
}

void AgentsService::OnChanged() {
  changed_callbacks_.Notify();
  OnActivity();
}

bool AgentsService::Forget(base::FunctionRef<bool(const Agent&)> is_gone) {
  // Out of the list first, because the tabs that they have go back to the
  // person, and whoever sees it can look here.
  const auto gone = std::ranges::stable_partition(
      agents_, [&](const auto& agent) { return !is_gone(*agent); });
  const std::vector<std::unique_ptr<Agent>> forgotten(
      std::make_move_iterator(gone.begin()),
      std::make_move_iterator(gone.end()));
  agents_.erase(gone.begin(), gone.end());
  return !forgotten.empty();
}

void AgentsService::ForgetGone() {
  const base::TimeTicks limit = base::TimeTicks::Now() - kTimeToComeBack;
  if (Forget([&](const Agent& agent) {
        return !agent.is_connected() && !agent.is_watched() &&
               agent.gone_time() <= limit;
      })) {
    OnChanged();
  }
}

void AgentsService::Connect(const std::string& version,
                            const std::string& key,
                            const std::string& profile,
                            const std::string& client,
                            mojo::PendingRemote<mojom::AgentProgram> asker,
                            ConnectCallback callback) {
  if (!settings_.is_on()) {
    std::move(callback).Run(base::unexpected(mojom::ConnectError::kOff));
    return;
  }
  const AuthorizedProgram* const program = settings_.FindProgramBySecret(key);
  if (!program) {
    std::move(callback).Run(
        base::unexpected(mojom::ConnectError::kNotAuthorized));
    return;
  }
  if (version != version_info::GetVersionNumber()) {
    std::move(callback).Run(
        base::unexpected(mojom::ConnectError::kOtherVersion));
    return;
  }
  const auto returned = std::ranges::find_if(agents_, [&](const auto& agent) {
    const AgentProfile* const asked =
        profile.empty() ? nullptr : settings_.FindProfileByName(profile);
    return !agent->is_connected() &&
           agent->IsSameAs(program->id, asked ? asked->id : std::string(),
                           LimitClient(client));
  });
  if (returned != agents_.end()) {
    Agent* const agent = returned->get();
    agent->ComeBack(std::move(asker));
    Answer(agent, std::move(callback));
    return;
  }
  if (!HasRoom()) {
    std::move(callback).Run(
        base::unexpected(mojom::ConnectError::kTooManyAgents));
    return;
  }
  const AgentProfile* const asked =
      profile.empty() ? nullptr : settings_.FindProfileByName(profile);
  auto agent = std::make_unique<Agent>(this, program->id,
                                       asked ? asked->id : std::string(),
                                       LimitClient(client), std::move(asker));
  if ((!profile.empty() && !asked) || !agent->GetProfile()) {
    std::move(callback).Run(
        base::unexpected(mojom::ConnectError::kProfileNotAllowed));
    return;
  }

  agents_.push_back(std::move(agent));
  Answer(agents_.back().get(), std::move(callback));
}

Agent* AgentsService::FindAgent(const std::string& program) const {
  const auto agent = std::ranges::find(
      agents_, program,
      [](const auto& each) -> const std::string& { return each->program(); });
  return agent == agents_.end() ? nullptr : agent->get();
}

AgentsService::GivenPage AgentsService::FindGivenPage(
    content::WebContents* contents) const {
  for (const std::unique_ptr<Agent>& agent : agents_) {
    for (const std::unique_ptr<AgentPage>& page : agent->pages().pages()) {
      const tabs::TabInterface* const tab = agent->pages().GetTab(*page);
      if (tab && tab->GetContents() == contents) {
        return {agent.get(), page.get()};
      }
    }
  }
  return {};
}

bool AgentsService::HasRoom() const {
  return std::ranges::count_if(agents_, &Agent::is_connected) <
         settings_.max_agents();
}

mojo::PendingRemote<mojom::AgentHost> AgentsService::ConnectOwn(
    const std::string& program) {
  const AuthorizedProgram* const found = settings_.FindProgram(program);
  if (!settings_.is_on() || !found || !HasRoom()) {
    return mojo::NullRemote();
  }
  agents_.push_back(std::make_unique<Agent>(this, program,
                                            /*profile=*/std::string(),
                                            found->name, mojo::NullRemote()));
  return Bind(agents_.back().get());
}

void AgentsService::RemoveOwn(const std::string& program) {
  settings_.RemoveOwnProgram(program);
  // After its agent, which uses it.
  if (!FindAgent(program)) {
    patience_.erase(program);
  }
}

mojo::PendingRemote<mojom::AgentHost> AgentsService::Bind(Agent* agent) {
  auto remote = agent->Bind(base::BindOnce(&AgentsService::OnDisconnected,
                                           base::Unretained(this), agent));
  OnChanged();
  return remote;
}

void AgentsService::Answer(Agent* agent, ConnectCallback callback) {
  std::move(callback).Run(Bind(agent));
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&FindOpener, server_->current_connection_info().pid),
      base::BindOnce(
          [](base::WeakPtr<AgentsService> service, base::WeakPtr<Agent> agent,
             base::FilePath opener) {
            if (agent) {
              agent->set_opener(std::move(opener));
              service->OnChanged();
            }
          },
          weak_factory_.GetWeakPtr(), agent->GetWeakPtr()));
}

void AgentsService::DeleteHistory(base::Time begin, base::Time end) {
  // The page that shows it reads it again.
  log_.DeleteBetween(
      begin, end,
      base::BindOnce(&AgentsService::OnActivity, weak_factory_.GetWeakPtr()));
}

void AgentsService::Shutdown() {
  Stop();
}

void AgentsService::Stop() {
  terminating_subscription_ = {};
  settings_subscription_ = {};
  spaces_subscription_ = {};
  Forget([](const Agent&) { return true; });
  server_.reset();
}

void AgentsService::OnSettingsChanged() {
  log_.SetDaysToKeep(settings_.days_to_keep());
  Forget([](const Agent& agent) { return !agent.GetProfile(); });
  for (const std::unique_ptr<Agent>& agent : agents_) {
    agent->OnSettingsChanged();
  }
  // Once it's there, it stays: Windows doesn't let anybody create it again
  // while a bridge is open. Connect() rejects them in the meantime.
  if (!server_ && settings_.is_on() && settings_.HasPrograms()) {
    named_mojo_ipc_server::EndpointOptions options(
        GetAgentPipeName(settings_.channel()), std::string(kAgentDoorPipe),
        MOJO_SEND_INVITATION_FLAG_UNTRUSTED_PROCESS, GetPipeAccess());
    server_ = std::make_unique<
        named_mojo_ipc_server::NamedMojoIpcServer<mojom::AgentDoor>>(
        options,
        base::BindRepeating(
            [](mojom::AgentDoor* door,
               const named_mojo_ipc_server::ConnectionInfo&) { return door; },
            base::Unretained(this)));
    server_->StartServer();
  }
  OnChanged();
}

void AgentsService::OnDisconnected(Agent* agent) {
  agent->OnProgramGone();
  if (agent->pages().pages().empty() && agent->order() != Agent::Order::kStop) {
    // There's nothing to come back to.
    Forget([&](const Agent& other) { return &other == agent; });
  } else {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&AgentsService::ForgetGone, weak_factory_.GetWeakPtr()),
        kTimeToComeBack);
  }
  OnChanged();
}

// static
AgentsService* AgentsServiceFactory::GetForProfile(Profile* profile) {
  return static_cast<AgentsService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
AgentsServiceFactory* AgentsServiceFactory::GetInstance() {
  static base::NoDestructor<AgentsServiceFactory> instance;
  return instance.get();
}

AgentsServiceFactory::AgentsServiceFactory()
    : ProfileKeyedServiceFactory("MunkinAgentsService") {
  DependsOn(SpacesServiceFactory::GetInstance());
}

AgentsServiceFactory::~AgentsServiceFactory() = default;

std::unique_ptr<KeyedService>
AgentsServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  return base::FeatureList::IsEnabled(kMunkinAgents)
             ? std::make_unique<AgentsService>(
                   Profile::FromBrowserContext(context))
             : nullptr;
}

void AgentsServiceFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  AgentSettings::RegisterPrefs(registry);
}

bool AgentsServiceFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

bool AgentsServiceFactory::ServiceIsNULLWhileTesting() const {
  return true;
}

}  // namespace munkin
