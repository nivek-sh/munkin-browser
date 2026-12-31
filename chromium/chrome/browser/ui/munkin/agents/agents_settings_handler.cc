// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/agents_settings_handler.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/program_setup.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/agents/stop_shortcut.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/spaces/space_container.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "chrome/browser/ui/select_file_policy/chrome_select_file_policy.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "ui/base/accelerators/global_accelerator_listener/global_accelerator_listener.h"
#include "ui/base/l10n/time_format.h"
#include "ui/shell_dialogs/selected_file_info.h"

namespace munkin {

namespace {

std::vector<std::string> ToStrings(const base::ListValue& list) {
  std::vector<std::string> strings;
  for (const base::Value& value : list) {
    if (value.is_string()) {
      strings.push_back(value.GetString());
    }
  }
  return strings;
}

base::ListValue ToList(const std::vector<std::string>& strings) {
  base::ListValue list;
  for (const std::string& string : strings) {
    list.Append(string);
  }
  return list;
}

// Returns the same text for the spaces with the same sessions. It's empty for
// the ones without a container.
std::string GetContainer(Profile* profile, const Space& space) {
  const std::optional<content::StoragePartitionConfig> partition =
      GetSpacePartition(profile, space);
  return partition && !partition->is_default()
             ? base::StrCat({partition->partition_domain(), "/",
                             partition->partition_name()})
             : std::string();
}

std::string_view GetErrorName(AgentSiteError error) {
  switch (error) {
    case AgentSiteError::kNotASite:
      return "invalid";
    case AgentSiteError::kHasPath:
      return "path";
    case AgentSiteError::kIsSuffix:
      return "wide";
  }
}

constexpr auto kLastWindows = {AgentSettings::LastWindow::kAsk,
                               AgentSettings::LastWindow::kKeep,
                               AgentSettings::LastWindow::kStop};

std::string_view GetLastWindowName(AgentSettings::LastWindow last_window) {
  switch (last_window) {
    case AgentSettings::LastWindow::kAsk:
      return "ask";
    case AgentSettings::LastWindow::kKeep:
      return "keep";
    case AgentSettings::LastWindow::kStop:
      return "stop";
  }
}

// Adds to `labels` how the sites with letters of other alphabets are shown.
void AddLabels(const std::vector<std::string>& sites, base::DictValue& labels) {
  for (const std::string& site : sites) {
    const std::string label = base::UTF16ToUTF8(GetAgentSiteForDisplay(site));
    if (label != site) {
      labels.Set(site, label);
    }
  }
}

}  // namespace

AgentsSettingsHandler::AgentsSettingsHandler(AgentsService* service)
    : service_(*service) {}

AgentsSettingsHandler::~AgentsSettingsHandler() {
  SetTypingShortcut(false);
  if (dialog_) {
    dialog_->ListenerDestroyed();
  }
}

void AgentsSettingsHandler::RegisterMessages() {
  const auto add =
      [&](std::string_view name,
          void (AgentsSettingsHandler::*method)(const base::ListValue&)) {
        web_ui()->RegisterMessageCallback(
            name, base::BindRepeating(method, base::Unretained(this)));
      };
  add("getAgents", &AgentsSettingsHandler::GetState);
  add("setAgentsOn", &AgentsSettingsHandler::SetOn);
  add("saveAgentProfile", &AgentsSettingsHandler::SaveProfile);
  add("removeAgentProfile", &AgentsSettingsHandler::RemoveProfile);
  add("parseAgentSites", &AgentsSettingsHandler::ParseSites);
  add("setAgentBlockedSites", &AgentsSettingsHandler::SetBlockedSites);
  add("setAgentsLastWindow", &AgentsSettingsHandler::SetLastWindow);
  add("selectAgentFile", &AgentsSettingsHandler::SelectFile);
  add("getAgentModels", &AgentsSettingsHandler::GetModels);
  add("connectAgentProgram", &AgentsSettingsHandler::ConnectProgram);
  add("editAgentProgram", &AgentsSettingsHandler::EditProgram);
  add("removeAgentProgram", &AgentsSettingsHandler::RemoveProgram);
  add("setMaxAgents", &AgentsSettingsHandler::SetMaxAgents);
  add("setAgentsDaysToKeep", &AgentsSettingsHandler::SetDaysToKeep);
  add("setAgentsStopShortcut", &AgentsSettingsHandler::SetStopShortcut);
  add("setIsTypingAgentsShortcut", &AgentsSettingsHandler::SetIsTypingShortcut);
}

void AgentsSettingsHandler::OnJavascriptAllowed() {
  const base::RepeatingClosure tell = base::BindRepeating(
      [](AgentsSettingsHandler* handler) {
        handler->FireWebUIListener("agents-changed", handler->Describe());
      },
      base::Unretained(this));
  subscription_ = service_->RegisterChanged(tell);
  // It's of all the profiles, so another one can change it.
  local_state_.Init(g_browser_process->local_state());
  local_state_.Add(kStopShortcutPref, tell);
}

void AgentsSettingsHandler::OnJavascriptDisallowed() {
  subscription_ = {};
  local_state_.Reset();
  SetTypingShortcut(false);
  weak_factory_.InvalidateWeakPtrs();
}

void AgentsSettingsHandler::GetState(const base::ListValue& args) {
  AllowJavascript();
  ResolveJavascriptCallback(args[0], Describe());
}

void AgentsSettingsHandler::SetOn(const base::ListValue& args) {
  service_->settings().SetOn(args[1].GetBool());
  ResolveJavascriptCallback(args[0], true);
}

void AgentsSettingsHandler::SaveProfile(const base::ListValue& args) {
  const std::optional<AgentProfile> profile =
      AgentProfile::FromValue(args[1].GetDict());
  ResolveJavascriptCallback(
      args[0], profile && service_->settings().SaveProfile(*profile));
}

void AgentsSettingsHandler::RemoveProfile(const base::ListValue& args) {
  ResolveJavascriptCallback(
      args[0], service_->settings().RemoveProfile(args[1].GetString()));
}

void AgentsSettingsHandler::ParseSites(const base::ListValue& args) {
  const bool is_allowed = args[2].GetBool();
  base::ListValue results;
  for (const std::string& text : ToStrings(args[1].GetList())) {
    const base::expected<std::string, AgentSiteError> site =
        ParseAgentSite(base::UTF8ToUTF16(text), is_allowed);
    results.Append(
        site.has_value()
            ? base::DictValue()
                  .Set("site", *site)
                  .Set("label", GetAgentSiteForDisplay(*site))
            : base::DictValue().Set("error", GetErrorName(site.error())));
  }
  ResolveJavascriptCallback(args[0], results);
}

void AgentsSettingsHandler::SetBlockedSites(const base::ListValue& args) {
  service_->settings().SetBlockedSites(ToStrings(args[1].GetList()));
  ResolveJavascriptCallback(args[0], true);
}

void AgentsSettingsHandler::SetLastWindow(const base::ListValue& args) {
  for (const auto last_window : kLastWindows) {
    if (args[1].GetString() == GetLastWindowName(last_window)) {
      service_->settings().SetLastWindow(last_window);
    }
  }
  ResolveJavascriptCallback(args[0], true);
}

void AgentsSettingsHandler::SelectFile(const base::ListValue& args) {
  if (dialog_) {
    ResolveJavascriptCallback(args[0], base::DictValue());
    return;
  }
  const bool is_folder = args[1].GetBool();
  dialog_callback_ = args[0].GetString();
  content::WebContents* const contents = web_ui()->GetWebContents();
  dialog_ = ui::SelectFileDialog::Create(
      this, std::make_unique<ChromeSelectFilePolicy>(contents));
  ui::SelectFileDialog::FileTypeInfo info;
  info.allowed_paths = ui::SelectFileDialog::FileTypeInfo::NATIVE_PATH;
  info.include_all_files = true;
  dialog_->SelectFile(is_folder ? ui::SelectFileDialog::SELECT_FOLDER
                                : ui::SelectFileDialog::SELECT_OPEN_FILE,
                      /*title=*/std::u16string(),
                      /*default_path=*/base::FilePath(), &info,
                      /*file_type_index=*/0,
                      /*default_extension=*/base::FilePath::StringType(),
                      contents->GetTopLevelNativeWindow(), /*caller=*/nullptr);
}

void AgentsSettingsHandler::FileSelected(const ui::SelectedFileInfo& file,
                                         int index) {
  EndSelection(CanListPath(file.path())
                   ? base::DictValue().Set("path", file.path().AsUTF8Unsafe())
                   : base::DictValue().Set("notAllowed", true));
}

void AgentsSettingsHandler::FileSelectionCanceled() {
  EndSelection(base::DictValue());
}

void AgentsSettingsHandler::EndSelection(base::DictValue result) {
  dialog_ = nullptr;
  if (IsJavascriptAllowed()) {
    ResolveJavascriptCallback(base::Value(dialog_callback_), result);
  }
}

void AgentsSettingsHandler::GetModels(const base::ListValue& args) {
  const std::optional<AgentProgram> program =
      GetProgramFromId(args[1].GetString());
  AiService* const ai = AiServiceFactory::GetForProfile(service_->profile());
  if (!program || !ai) {
    ResolveJavascriptCallback(args[0], base::ListValue());
    return;
  }
  ai->GetModels(*program, base::BindOnce(&AgentsSettingsHandler::OnModels,
                                         weak_factory_.GetWeakPtr(),
                                         args[0].GetString()));
}

void AgentsSettingsHandler::OnModels(const std::string& callback,
                                     const std::vector<AgentModel>& models) {
  base::ListValue list;
  for (const AgentModel& model : models) {
    base::ListValue efforts;
    for (const std::string& effort : model.efforts) {
      efforts.Append(base::DictValue()
                         .Set("id", effort)
                         .Set("name", DescribeEffort(effort)));
    }
    list.Append(base::DictValue()
                    .Set("id", model.id)
                    .Set("name", model.name)
                    .Set("efforts", std::move(efforts))
                    .Set("defaultEffort", model.default_effort));
  }
  ResolveJavascriptCallback(base::Value(callback), list);
}

void AgentsSettingsHandler::ConnectProgram(const base::ListValue& args) {
  const std::string& callback = args[0].GetString();
  const std::string& kind = args[1].GetString();
  const std::string& name = args[2].GetString();
  const std::string& profile = args[3].GetString();
  AgentSettings& settings = service_->settings();
  const std::string key = settings.AddProgram(name, kind, profile);
  if (key.empty()) {
    ResolveJavascriptCallback(args[0], base::DictValue());
    return;
  }
  settings.SetOn(true);

  const base::FilePath bridge = GetBridgePath();
  const std::optional<AgentProgram> program = GetProgramFromId(kind);
  AiService* const ai = AiServiceFactory::GetForProfile(service_->profile());
  const base::FilePath path =
      program && ai ? ai->GetPath(*program) : base::FilePath();
  if (path.empty()) {
    ResolveJavascriptCallback(args[0],
                              base::DictValue()
                                  .Set("wasAdded", false)
                                  .Set("command", GetBridgeCommand(bridge, key))
                                  .Set("json", GetBridgeJson(bridge, key)));
    return;
  }
  // What to run by hand if it can't be done.
  std::string command = path.BaseName().RemoveExtension().AsUTF8Unsafe();
  for (const std::string& arg : GetArgumentsToAdd(*program, bridge, key)) {
    const bool has_spaces = arg.find(' ') != std::string::npos;
    base::StrAppend(&command,
                    {has_spaces ? " \"" : " ", arg, has_spaces ? "\"" : ""});
  }
  AddBridge(*program, path, key,
            base::BindOnce(&AgentsSettingsHandler::OnBridgeAdded,
                           weak_factory_.GetWeakPtr(), callback, command));
}

void AgentsSettingsHandler::OnBridgeAdded(const std::string& callback,
                                          const std::string& command,
                                          bool was_added) {
  base::DictValue result = base::DictValue().Set("wasAdded", was_added);
  if (!was_added) {
    result.Set("command", command);
  }
  ResolveJavascriptCallback(base::Value(callback), result);
}

void AgentsSettingsHandler::EditProgram(const base::ListValue& args) {
  ResolveJavascriptCallback(
      args[0],
      service_->settings().EditProgram(
          args[1].GetString(), args[2].GetString(), args[3].GetString(),
          ToStrings(args[4].GetList()), GetAskPlace(args[5].GetString()),
          GetProgramMode(args[6].GetString())));
}

void AgentsSettingsHandler::RemoveProgram(const base::ListValue& args) {
  AgentSettings& settings = service_->settings();
  const std::string& id = args[1].GetString();
  if (const AuthorizedProgram* const removed = settings.FindProgram(id)) {
    const std::string kind = removed->kind;
    settings.RemoveProgram(id);
    // The settings of the program only have the last one that was added.
    const bool is_last = std::ranges::none_of(
        settings.programs(),
        [&](const AuthorizedProgram& other) { return other.kind == kind; });
    const std::optional<AgentProgram> program = GetProgramFromId(kind);
    AiService* const ai = AiServiceFactory::GetForProfile(service_->profile());
    if (const base::FilePath path =
            program && ai ? ai->GetPath(*program) : base::FilePath();
        is_last && !path.empty()) {
      RemoveBridge(*program, path);
    }
  }
  ResolveJavascriptCallback(args[0], true);
}

void AgentsSettingsHandler::SetMaxAgents(const base::ListValue& args) {
  service_->settings().SetMaxAgents(args[1].GetInt());
  ResolveJavascriptCallback(args[0], true);
}

void AgentsSettingsHandler::SetDaysToKeep(const base::ListValue& args) {
  service_->settings().SetDaysToKeep(args[1].GetInt());
  ResolveJavascriptCallback(args[0], true);
}

void AgentsSettingsHandler::SetStopShortcut(const base::ListValue& args) {
  // Otherwise it couldn't tell whether another program has it.
  SetTypingShortcut(false);
  const StopShortcut::Error error =
      StopShortcut::Get().SetKeys(args[1].GetString());
  ResolveJavascriptCallback(args[0],
                            error == StopShortcut::Error::kTooSimple ? "simple"
                            : error == StopShortcut::Error::kTaken   ? "taken"
                                                                     : "");
}

void AgentsSettingsHandler::SetIsTypingShortcut(const base::ListValue& args) {
  SetTypingShortcut(args[1].GetBool());
  ResolveJavascriptCallback(args[0], true);
}

void AgentsSettingsHandler::SetTypingShortcut(bool is_typing) {
  if (is_typing_shortcut_ != is_typing) {
    is_typing_shortcut_ = is_typing;
    if (ui::GlobalAcceleratorListener* const listener =
            ui::GlobalAcceleratorListener::GetInstance()) {
      listener->SetShortcutHandlingSuspended(is_typing);
    }
  }
}

base::DictValue AgentsSettingsHandler::Describe() const {
  AgentSettings& settings = service_->settings();
  Profile* const profile = service_->profile();
  base::DictValue labels;
  AddLabels(settings.blocked_sites(), labels);

  base::ListValue profiles;
  for (const AgentProfile& each : settings.profiles()) {
    profiles.Append(each.ToValue());
    for (const auto& [space, permissions] : each.spaces) {
      AddLabels(permissions.allowed_sites, labels);
      AddLabels(permissions.blocked_sites, labels);
    }
  }

  const base::Time now = base::Time::Now();
  base::ListValue programs;
  for (const AuthorizedProgram& each : settings.programs()) {
    base::ListValue openers;
    for (const auto& agent : service_->agents()) {
      if (agent->program() == each.id) {
        openers.Append(agent->opener().AsUTF8Unsafe());
      }
    }
    programs.Append(
        base::DictValue()
            .Set("id", each.id)
            .Set("name", each.name)
            .Set("profile", each.profile)
            .Set("otherProfiles", ToList(each.other_profiles))
            .Set("askPlace", GetAskPlaceName(each.ask_place))
            .Set("mode", GetProgramModeName(each.mode))
            .Set("lastUsed",
                 each.last_used.is_null()
                     ? std::u16string()
                     : ui::TimeFormat::Simple(
                           ui::TimeFormat::FORMAT_ELAPSED,
                           ui::TimeFormat::LENGTH_LONG,
                           std::max(now - each.last_used, base::TimeDelta())))
            .Set("openers", std::move(openers)));
  }

  base::ListValue spaces;
  if (const SpacesService* const service =
          SpacesServiceFactory::GetForProfile(profile)) {
    for (size_t i = 0; i < service->spaces().size(); ++i) {
      const Space& space = service->spaces()[i];
      spaces.Append(
          base::DictValue()
              .Set("id", space.id)
              .Set("name", service->GetDisplayName(i))
              .Set("color", space.theme && !space.theme->colors.empty()
                                ? FormatColor(space.theme->colors[0])
                                : std::string())
              .Set("container", GetContainer(profile, space)));
    }
  }

  base::ListValue installed;
  AgentChoice default_ai;
  if (const AiService* const ai = AiServiceFactory::GetForProfile(profile)) {
    default_ai = ai->GetDefaultChoice();
    for (const AgentProgram program : ai->GetPrograms()) {
      installed.Append(base::DictValue()
                           .Set("id", GetProgramId(program))
                           .Set("name", GetProgramName(program)));
    }
  }

  return base::DictValue()
      .Set("isOn", settings.is_on())
      .Set("profiles", std::move(profiles))
      .Set("programs", std::move(programs))
      .Set("spaces", std::move(spaces))
      .Set("installed", std::move(installed))
      .Set("defaultAi", default_ai.ToValue())
      .Set("maxAgents", settings.max_agents())
      .Set("daysToKeep", settings.days_to_keep())
      .Set("stopShortcut",
           g_browser_process->local_state()->GetString(kStopShortcutPref))
      .Set("lastWindow", GetLastWindowName(settings.last_window()))
      .Set("blockedSites", ToList(settings.blocked_sites()))
      .Set("labels", std::move(labels));
}

}  // namespace munkin
