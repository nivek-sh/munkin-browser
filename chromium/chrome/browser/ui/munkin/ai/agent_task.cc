// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_task.h"

#include <optional>
#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/munkin_mcp/tools.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace munkin {

namespace {

// What the person can see of it. It's enough for any that they can wait for.
constexpr size_t kMaxEntries = 2000;

AgentToolResult MakeError(std::string text) {
  AgentToolResult result;
  result.is_error = true;
  result.texts = {std::move(text)};
  return result;
}

AgentToolResult ToResult(mojom::ToolResultPtr result) {
  if (!result) {
    return MakeError(
        "not_connected: The browser has let go of you. Stop, and "
        "tell the person where you were.");
  }
  AgentToolResult converted;
  converted.is_error = result->is_error;
  converted.texts = std::move(result->texts);
  if (result->picture) {
    converted.picture = std::move(*result->picture);
  }
  return converted;
}

}  // namespace

// static
base::expected<std::unique_ptr<AgentTask>, std::string_view> AgentTask::Create(
    AgentsService* service,
    AgentProgram program,
    const std::string& profile,
    AgentMode mode,
    base::RepeatingClosure on_changed) {
  if (!service || !service->settings().is_on()) {
    return base::unexpected("agents_off");
  }
  if (!service->HasRoom()) {
    return base::unexpected("too_many_agents");
  }
  const std::optional<AgentSettings::OwnProgram> own =
      service->settings().AddOwnProgram(std::string(GetProgramName(program)),
                                        std::string(GetProgramId(program)),
                                        profile, mode);
  if (!own) {
    return base::unexpected("no_profile");
  }
  return base::WrapUnique(new AgentTask(service, own->id, own->key, profile,
                                        std::move(on_changed)));
}

AgentTask::AgentTask(AgentsService* service,
                     std::string id,
                     std::string key,
                     const std::string& profile,
                     base::RepeatingClosure on_changed)
    : service_(*service),
      id_(std::move(id)),
      key_(std::move(key)),
      profile_(profile) {
  log_subscription_ = service->log().RegisterAdded(
      base::BindRepeating(&AgentTask::OnLogged, base::Unretained(this)));
  agents_subscription_ = service->RegisterChanged(
      base::BindRepeating(&AgentTask::GiveTab, base::Unretained(this)));
  // It may destroy this.
  activity_subscription_ = service->RegisterActivity(std::move(on_changed));
}

AgentTask::~AgentTask() {
  agents_subscription_ = {};
  log_subscription_ = {};
  activity_subscription_ = {};
  host_.reset();
  service_->RemoveOwn(id_);
}

// static
base::ListValue AgentTask::GetTools() {
  base::ListValue tools;
  for (const Tool& tool : munkin::GetTools()) {
    tools.Append(DescribeTool(tool));
  }
  return tools;
}

void AgentTask::SetMode(AgentMode mode) {
  service_->settings().SetOwnMode(id_, mode);
}

Agent* AgentTask::GetAgent() const {
  return service_->FindAgent(id_);
}

void AgentTask::Begin() {
  start_ = base::Time::Now();
  end_ = base::Time();
  entries_.clear();
  if (const AgentProfile* const profile =
          service_->settings().FindProfile(profile_)) {
    profile_name_ = profile->name;
  }
  if (Agent* const agent = GetAgent()) {
    agent->set_is_resting(false);
    // The person has asked for it, so they aren't tired of it anymore.
    if (agent->order() != Agent::Order::kWork || agent->is_paused()) {
      agent->Work();
    }
  }
}

void AgentTask::Give(tabs::TabHandle tab) {
  given_tab_ = tab;
  GiveTab();
}

void AgentTask::GiveTab() {
  tabs::TabInterface* const tab = given_tab_.Get();
  Agent* const agent = GetAgent();
  if (!tab || !agent) {
    return;
  }
  given_tab_ = tabs::TabHandle::Null();
  if (!agent->pages().CheckTab(tab)) {
    agent->TakeTab(tab);
  }
}

void AgentTask::End() {
  end_ = base::Time::Now();
  given_tab_ = tabs::TabHandle::Null();
  if (Agent* const agent = GetAgent()) {
    agent->pages().ReturnAllTabs(MakeTakenBackError());
    agent->set_is_resting(true);
    service_->OnActivity();
  }
}

void AgentTask::CallTool(
    AgentToolCall call,
    base::OnceCallback<void(const base::Value& id,
                            const AgentToolResult& result)> callback) {
  const Tool* const tool = FindTool(call.tool);
  if (!tool) {
    std::move(callback).Run(
        call.id, MakeError(base::StrCat({"Unknown tool: ", call.tool})));
    return;
  }
  // The bridge does it for the others.
  if (const std::optional<std::string> error =
          CheckArguments(*tool, call.arguments)) {
    std::move(callback).Run(
        call.id, MakeError(base::StrCat({"invalid_arguments: ", *error})));
    return;
  }
  if (!host_) {
    mojo::PendingRemote<mojom::AgentHost> host = service_->ConnectOwn(id_);
    if (!host) {
      std::move(callback).Run(
          call.id,
          MakeError("too_many_agents: Munkin already has as many agents as it "
                    "can. Another one has to finish first."));
      return;
    }
    host_.Bind(std::move(host));
    host_.reset_on_disconnect();
  }
  host_->CallTool(
      call.tool, std::move(call.arguments), /*mode=*/std::nullopt,
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(
              [](base::OnceCallback<void(const base::Value&,
                                         const AgentToolResult&)> callback,
                 base::Value id, mojom::ToolResultPtr result) {
                std::move(callback).Run(id, ToResult(std::move(result)));
              },
              std::move(callback), std::move(call.id)),
          nullptr));
}

base::DictValue AgentTask::Describe() const {
  const std::vector<const AgentLogEntry*> steps = GetStepsToShow(entries_);
  // In each space there's a different session.
  std::set<std::pair<std::string, std::string>> sites;
  int questions = 0;
  for (const AgentLogEntry* const step : steps) {
    if (!step->site.empty()) {
      sites.emplace(step->space, GetAgentSiteOf(GURL(base::StrCat(
                                     {url::kHttpsScheme, "://", step->site}))));
    }
    questions += GetStepKind(*step) == "question";
  }
  base::DictValue task =
      base::DictValue()
          .Set("profile", profile_name_)
          .Set("start", start_.InMillisecondsFSinceUnixEpoch())
          .Set("summary",
               JoinDetails(
                   {DescribeCount(IDS_MUNKIN_AGENTS_WATCH_COUNT_STEPS,
                                  static_cast<int>(steps.size())),
                    DescribeCount(IDS_MUNKIN_AGENTS_WATCH_COUNT_SITES,
                                  static_cast<int>(sites.size())),
                    DescribeCount(IDS_MUNKIN_AGENTS_WATCH_COUNT_QUESTIONS,
                                  questions)}));
  // Where to find it in the history.
  if (!entries_.empty() && service_->log().KeepsAnything()) {
    const AgentLogEntry& first = entries_.front();
    task.Set("run",
             base::StrCat({first.agent, "-",
                           base::NumberToString(
                               first.time.InMillisecondsSinceUnixEpoch())}));
  }
  if (!end_.is_null()) {
    task.Set("end", end_.InMillisecondsFSinceUnixEpoch());
  }
  return task;
}

void AgentTask::OnLogged(const AgentLogEntry& entry) {
  const Agent* const agent = GetAgent();
  if (agent && entry.agent == agent->log_id() && end_.is_null() &&
      entries_.size() < kMaxEntries) {
    entries_.push_back(entry);
  }
}

}  // namespace munkin
