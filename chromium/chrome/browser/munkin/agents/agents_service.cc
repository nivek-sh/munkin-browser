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
#include "base/task/thread_pool.h"
#include "base/types/expected.h"
#include "base/uuid.h"
#include "base/win/win_util.h"
#include "chrome/browser/lifetime/termination_notification.h"
#include "chrome/browser/munkin/agents/agent.h"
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
constexpr size_t kMaxAgents = 4;
constexpr size_t kMaxClientSize = 80;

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

BASE_FEATURE(kMunkinAgents, base::FEATURE_DISABLED_BY_DEFAULT);

AgentsService::AgentsService(Profile* profile)
    : profile_(*profile),
      settings_(profile->GetPrefs()),
      log_(profile->GetPath().Append(kDirectory)) {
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
    if (const AgentQuestion* const question = agent->questions().pending()) {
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
  changed_callbacks_.Notify();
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
  if (agents_.size() >= kMaxAgents) {
    std::move(callback).Run(
        base::unexpected(mojom::ConnectError::kTooManyAgents));
    return;
  }
  const AgentProfile* const asked =
      profile.empty() ? nullptr : settings_.FindProfileByName(profile);
  auto agent = std::make_unique<Agent>(
      this, program->id, asked ? asked->id : std::string(),
      std::string(base::TruncateUTF8ToByteSize(client, kMaxClientSize)),
      std::move(asker));
  if ((!profile.empty() && !asked) || !agent->GetProfile()) {
    std::move(callback).Run(
        base::unexpected(mojom::ConnectError::kProfileNotAllowed));
    return;
  }

  Agent* const added = agent.get();
  std::move(callback).Run(added->Bind(base::BindOnce(
      &AgentsService::OnDisconnected, base::Unretained(this), added)));
  agents_.push_back(std::move(agent));
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&FindOpener, server_->current_connection_info().pid),
      base::BindOnce(
          [](base::WeakPtr<AgentsService> service, base::WeakPtr<Agent> agent,
             base::FilePath opener) {
            if (agent) {
              agent->set_opener(std::move(opener));
              service->changed_callbacks_.Notify();
            }
          },
          weak_factory_.GetWeakPtr(), added->GetWeakPtr()));
  changed_callbacks_.Notify();
}

void AgentsService::Shutdown() {
  Stop();
}

void AgentsService::Stop() {
  terminating_subscription_ = {};
  settings_subscription_ = {};
  spaces_subscription_ = {};
  agents_.clear();
  server_.reset();
}

void AgentsService::OnSettingsChanged() {
  std::erase_if(agents_, [&](const std::unique_ptr<Agent>& agent) {
    return !agent->GetProfile();
  });
  for (const std::unique_ptr<Agent>& agent : agents_) {
    agent->OnSettingsChanged();
  }
  // Once it's there, it stays: Windows doesn't let anybody create it again
  // while a bridge is open. Connect() rejects them in the meantime.
  if (!server_ && settings_.is_on() && !settings_.programs().empty()) {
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
  changed_callbacks_.Notify();
}

void AgentsService::OnDisconnected(Agent* agent) {
  std::erase_if(agents_, [&](const std::unique_ptr<Agent>& other) {
    return other.get() == agent;
  });
  changed_callbacks_.Notify();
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
