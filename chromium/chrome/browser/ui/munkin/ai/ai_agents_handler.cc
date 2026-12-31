// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_agents_handler.h"

#include <algorithm>
#include <set>
#include <string_view>
#include <vector>

#include "base/containers/adapters.h"
#include "base/containers/circular_deque.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_steps.h"
#include "chrome/browser/munkin/agents/agent_tabs.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/question_text.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/munkin/agents/agents_presence.h"
#include "chrome/browser/ui/munkin/agents/space_tabs.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/browser/ui/munkin/ai/agent_task.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/browser/ui/munkin/ai/ai_prefs.h"
#include "chrome/browser/ui/munkin/ai/browser_actions.h"
#include "chrome/browser/ui/munkin/ai/conversation.h"
#include "chrome/browser/ui/munkin/dialogs/file_chooser.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/tabs/public/tab_interface.h"
#include "components/url_formatter/elide_url.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "ui/base/l10n/l10n_util.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace munkin {

namespace {

// The keys of the preference.
constexpr std::string_view kStarted = "started";
constexpr std::string_view kSpaces = "spaces";
constexpr std::string_view kProfile = "profile";
constexpr std::string_view kChoice = "choice";
constexpr std::string_view kMode = "mode";

// What a profile lets do, in one or two sentences.
std::u16string DescribeProfile(const AgentProfile& profile,
                               const SpacesService& spaces,
                               bool is_supervised) {
  std::vector<std::u16string> acts;
  std::vector<std::u16string> reads;
  std::set<std::string_view> sites;
  bool asks = false;
  for (size_t i = 0; i < spaces.spaces().size(); ++i) {
    const auto found = profile.spaces.find(spaces.spaces()[i].id);
    if (found == profile.spaces.end()) {
      continue;
    }
    const SpacePermissions& permissions = found->second;
    if (permissions.access == SpaceAccess::kRead) {
      reads.push_back(spaces.GetDisplayName(i));
    } else if (permissions.access == SpaceAccess::kAct) {
      acts.push_back(spaces.GetDisplayName(i));
      sites.insert(permissions.allowed_sites.begin(),
                   permissions.allowed_sites.end());
      asks |= permissions.asks_for_others;
    }
  }

  std::vector<std::u16string> sentences;
  const bool acts_nowhere = acts.empty();
  if (acts_nowhere) {
    sentences.push_back(
        l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_TASK_ACTS_NOWHERE));
  } else {
    sentences.push_back(l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_TASK_ACTS,
                                                   JoinNames(std::move(acts))));
  }
  // In the other modes it doesn't ask before it goes to a site.
  if (!acts_nowhere && !(asks && !is_supervised)) {
    const int count = static_cast<int>(sites.size());
    sentences.push_back(
        !asks   ? l10n_util::GetPluralStringFUTF16(
                      IDS_MUNKIN_AGENTS_TASK_ONLY_SITES, count)
        : count ? l10n_util::GetPluralStringFUTF16(
                      IDS_MUNKIN_AGENTS_TASK_ASKS_OTHERS, count)
                : l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_TASK_ASKS_ALL));
  }
  if (!reads.empty()) {
    sentences.push_back(l10n_util::GetStringFUTF16(
        IDS_MUNKIN_AGENTS_TASK_READS, JoinNames(std::move(reads))));
  }
  return base::JoinString(sentences, u" ");
}

// The sentence of a question, in pieces. The ones of `text.parts` stand out.
base::ListValue SplitSentence(const QuestionText& text) {
  std::vector<size_t> offsets;
  const std::u16string sentence =
      l10n_util::GetStringFUTF16(text.sentence, text.parts, &offsets);
  std::vector<std::pair<size_t, size_t>> ranges;
  for (size_t i = 0; i < text.parts.size(); ++i) {
    if (!text.parts[i].empty()) {
      ranges.emplace_back(offsets[i], text.parts[i].size());
    }
  }
  std::ranges::sort(ranges);

  base::ListValue pieces;
  const auto add = [&](size_t begin, size_t end, bool is_strong) {
    if (begin < end) {
      pieces.Append(base::DictValue()
                        .Set("text", sentence.substr(begin, end - begin))
                        .Set("isStrong", is_strong));
    }
  };
  size_t done = 0;
  for (const auto& [begin, size] : ranges) {
    add(done, begin, /*is_strong=*/false);
    add(begin, begin + size, /*is_strong=*/true);
    done = begin + size;
  }
  add(done, sentence.size(), /*is_strong=*/false);
  return pieces;
}

// The ones that go one after the other in the same site are together.
base::ListValue DescribeSteps(base::span<const AgentLogEntry> entries) {
  base::ListValue groups;
  const std::vector<const AgentLogEntry*> steps = GetStepsToShow(entries);
  for (auto begin = steps.begin(); begin != steps.end();) {
    const std::string& site = (*begin)->site;
    const auto end =
        std::find_if(begin, steps.end(), [&](const AgentLogEntry* step) {
          return step->site != site || step->space != (*begin)->space;
        });
    base::ListValue list;
    for (auto step = begin; step != end; ++step) {
      list.Append(DescribeStepForPage(**step));
    }
    groups.Append(
        base::DictValue()
            .Set("site", site)
            .Set("url", base::StrCat({url::kHttpsScheme, "://", site}))
            .Set("count", DescribeCount(IDS_MUNKIN_AGENTS_WATCH_COUNT_STEPS,
                                        static_cast<int>(end - begin)))
            .Set("steps", std::move(list)));
    begin = end;
  }
  return groups;
}

base::ListValue DescribeButtons(const std::vector<QuestionButton>& buttons) {
  base::ListValue list;
  for (const QuestionButton& button : buttons) {
    list.Append(base::DictValue()
                    .Set("action", static_cast<int>(button.action))
                    .Set("reply", static_cast<int>(button.reply))
                    .Set("text", button.text)
                    .Set("isMain", button.is_main));
  }
  return list;
}

// Returns null if there's none. What waits for an answer hasn't happened yet.
const AgentStep* FindLastDone(const base::circular_deque<AgentStep>& steps) {
  for (const AgentStep& step : base::Reversed(steps)) {
    if (step.is_done && step.entry.error != "pending_approval") {
      return &step;
    }
  }
  return nullptr;
}

}  // namespace

AiAgentsHandler::AiAgentsHandler() = default;
AiAgentsHandler::~AiAgentsHandler() = default;

void AiAgentsHandler::RegisterMessages() {
  const auto add =
      [&](std::string_view message,
          void (AiAgentsHandler::*handle)(const base::ListValue&)) {
        web_ui()->RegisterMessageCallback(
            message, base::BindRepeating(handle, base::Unretained(this)));
      };
  add("getAgents", &AiAgentsHandler::HandleGetAgents);
  add("getSteps", &AiAgentsHandler::HandleGetSteps);
  add("startAgents", &AiAgentsHandler::HandleStart);
  add("setAgentProfile", &AiAgentsHandler::HandleSetProfile);
  add("setAgentMode", &AiAgentsHandler::HandleSetMode);
  add("setAgentChoice", &AiAgentsHandler::HandleSetChoice);
  add("pauseAgent", &AiAgentsHandler::HandlePause);
  add("seeAgent", &AiAgentsHandler::HandleSee);
  add("seeAgents", &AiAgentsHandler::HandleSeeAll);
  add("answerAgent", &AiAgentsHandler::HandleAnswer);
  add("openRun", &AiAgentsHandler::HandleOpenRun);
  add("openAgentSettings", &AiAgentsHandler::HandleOpenSettings);
  add("goToSpace", &AiAgentsHandler::HandleGoToSpace);
  add("getTabToGive", &AiAgentsHandler::HandleGetTabToGive);
}

void AiAgentsHandler::OnJavascriptAllowed() {
  BrowserWindowInterface* const browser = GetBrowser();
  AiService* const service = GetService();
  if (!browser || !service) {
    return;
  }
  service_observation_.Observe(service);
  if (AiColumn* const column = AiColumn::From(browser)) {
    offered_subscription_ = column->RegisterTabOffered(base::BindRepeating(
        &AiAgentsHandler::OnTabOffered, base::Unretained(this)));
  }
  if (AgentsService* const agents = GetAgents()) {
    agents_subscription_ = agents->RegisterChanged(base::BindRepeating(
        &AiAgentsHandler::SendState, base::Unretained(this)));
  }
  if (SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(browser->GetProfile())) {
    if (WindowSpaces* const window = spaces->GetOrCreate(browser)) {
      space_ = window->active_space();
      spaces_subscription_ = window->RegisterChanged(base::BindRepeating(
          &AiAgentsHandler::SendState, base::Unretained(this)));
    }
  }
}

void AiAgentsHandler::OnJavascriptDisallowed() {
  service_observation_.Reset();
  agents_subscription_ = {};
  offered_subscription_ = {};
  spaces_subscription_ = {};
  weak_factory_.InvalidateWeakPtrs();
}

void AiAgentsHandler::OnConversationChanged(const std::string& space) {
  SendState();
}

void AiAgentsHandler::OnAnswerChanged(const std::string& space,
                                      const base::DictValue& answer) {
  if (answer.contains("task")) {
    SendState();
  }
}

void AiAgentsHandler::OnAvailabilityChanged() {
  SendState();
}

void AiAgentsHandler::HandleGetAgents(const base::ListValue& args) {
  AllowJavascript();
  sent_ = GetState();
  ResolveJavascriptCallback(args[0], sent_);
}

void AiAgentsHandler::HandleGetSteps(const base::ListValue& args) {
  AllowJavascript();
  Conversation* const conversation = GetConversation();
  const AgentTask* const task = conversation ? conversation->task() : nullptr;
  ResolveJavascriptCallback(
      args[0], task ? DescribeSteps(task->entries()) : base::ListValue());
}

void AiAgentsHandler::HandleStart(const base::ListValue& args) {
  AgentsService* const agents = GetAgents();
  if (!agents) {
    return;
  }
  ScopedDictPrefUpdate(Profile::FromWebUI(web_ui())->GetPrefs(),
                       kAiAgentModePref)
      ->Set(kStarted, true);
  agents->settings().SetOn(true);
  SendState();
}

void AiAgentsHandler::HandleSetProfile(const base::ListValue& args) {
  SetInSpace(kProfile, args[0].Clone());
  SetInSpace(kChoice, std::nullopt);
  // It was for what the other one can do.
  SetInSpace(kMode, std::nullopt);
  SendState();
}

void AiAgentsHandler::HandleSetMode(const base::ListValue& args) {
  SetInSpace(kMode, args[0].Clone());
  // Also for what it's doing now.
  if (Conversation* const conversation = GetConversation();
      conversation && conversation->HasLiveTask()) {
    conversation->SetMode(GetMode());
  }
  SendState();
}

void AiAgentsHandler::HandleSetChoice(const base::ListValue& args) {
  if (!GetConversation() || !GetAgents()) {
    return;
  }
  // Without one, it's the one of the profile again.
  const std::optional<AgentChoice> choice =
      args[0].is_dict() ? AgentChoice::FromValue(args[0].GetDict())
                        : std::nullopt;
  SetInSpace(kChoice, choice && *choice != GetUsualChoice()
                          ? std::make_optional(base::Value(choice->ToValue()))
                          : std::nullopt);
  SendState();
}

void AiAgentsHandler::HandlePause(const base::ListValue& args) {
  if (Agent* const agent = GetAgent();
      agent && agent->order() != Agent::Order::kStop) {
    if (args[0].GetBool()) {
      agent->Wait();
    } else {
      agent->Work();
    }
  }
}

void AiAgentsHandler::HandleSee(const base::ListValue& args) {
  Agent* const agent = GetAgent();
  if (agent && agent->HasStarted()) {
    GetPresence()->ShowAgent(*agent);
  }
}

void AiAgentsHandler::HandleSeeAll(const base::ListValue& args) {
  if (AgentsPresence* const presence = GetPresence()) {
    presence->ShowAll();
  }
}

void AiAgentsHandler::HandleAnswer(const base::ListValue& args) {
  using Action = QuestionButton::Action;
  const std::optional<AgentQuestion> question = FindQuestion(args[0].GetInt());
  if (!question) {
    return;
  }
  Agent* const agent = GetAgent();
  const AgentProfile* const profile = agent->GetProfile();
  const QuestionButtons all = GetQuestionButtons(
      *question, profile ? profile->name : std::string(),
      !!agent->pages().Find(question->page), /*is_own=*/true);
  // It may have changed since the page showed it.
  const auto is_pressed = [&](const QuestionButton& button) {
    return static_cast<int>(button.action) == args[1].GetInt() &&
           static_cast<int>(button.reply) == args[2].GetInt();
  };
  const QuestionButton* pressed = nullptr;
  for (const std::vector<QuestionButton>* const buttons :
       {&all.buttons, &all.lasting}) {
    if (const auto found = std::ranges::find_if(*buttons, is_pressed);
        found != buttons->end()) {
      pressed = &*found;
    }
  }
  if (!pressed) {
    return;
  }
  switch (pressed->action) {
    case Action::kReply:
      GetAgents()->Reply(question->id, pressed->reply, question->file);
      break;
    case Action::kChooseFile:
      ChooseFileFor(question->id);
      break;
    case Action::kTakeControl:
      GetPresence()->TakeControl(*agent, question->page);
      break;
    case Action::kOpenPage:
      OpenTabInSpace(Profile::FromWebUI(web_ui()), question->space,
                     question->url);
      break;
    case Action::kClose:
      // The page hides it.
      break;
  }
}

void AiAgentsHandler::HandleOpenRun(const base::ListValue& args) {
  if (BrowserWindowInterface* const browser = GetBrowser()) {
    chrome::ShowSettingsSubPage(
        browser,
        base::StrCat({"agents/history/run?id=",
                      base::EscapeQueryParamValue(args[0].GetString(),
                                                  /*use_plus=*/false)}));
  }
}

void AiAgentsHandler::HandleOpenSettings(const base::ListValue& args) {
  if (BrowserWindowInterface* const browser = GetBrowser()) {
    chrome::ShowSettingsSubPage(browser, "agents");
  }
}

void AiAgentsHandler::HandleGoToSpace(const base::ListValue& args) {
  BrowserWindowInterface* const browser = GetBrowser();
  SpacesService* const spaces =
      browser ? SpacesServiceFactory::GetForProfile(browser->GetProfile())
              : nullptr;
  if (spaces && spaces->GetIndex(args[0].GetString())) {
    spaces->GetOrCreate(browser)->SwitchTo(args[0].GetString());
  }
}

void AiAgentsHandler::HandleGetTabToGive(const base::ListValue& args) {
  AllowJavascript();
  BrowserWindowInterface* const browser = GetBrowser();
  AiColumn* const column = browser ? AiColumn::From(browser) : nullptr;
  // The one that the person has chosen in the menu of the tabs, or the one that
  // is showing.
  tabs::TabInterface* const tab = !column ? nullptr
                                  : args[1].GetBool()
                                      ? column->TakeOfferedTab().Get()
                                      : browser->GetActiveTabInterface();
  ResolveJavascriptCallback(
      args[0],
      tab && CanShareTab(tab)
          ? base::Value(
                base::DictValue()
                    .Set("tab", tab->GetHandle().raw_value())
                    .Set("title", tab->GetContents()->GetTitle())
                    .Set("url",
                         tab->GetContents()->GetLastCommittedURL().spec())
                    .Set("problem", WhyNotGive(tab)))
          : base::Value());
}

void AiAgentsHandler::OnTabOffered() {
  FireWebUIListener("tab-offered");
}

std::u16string AiAgentsHandler::WhyNotGive(tabs::TabInterface* tab) {
  const AgentProfile* const used = GetUsedProfile().profile;
  // It's made the first time that it's needed.
  AgentProfile only_space;
  only_space.id = AgentSettings::GetSpaceProfileId(space_);
  only_space.spaces[space_].access = SpaceAccess::kAct;
  const std::optional<NoTab> reason =
      CheckTabToGive(Profile::FromWebUI(web_ui()), used ? *used : only_space,
                     GetAgents()->settings().blocked_sites(), tab);
  const base::DictValue* const space = GetInSpace();
  const base::DictValue* const changed =
      space ? space->FindDict(kChoice) : nullptr;
  const AgentChoice choice =
      GetAble((changed ? AgentChoice::FromValue(*changed) : std::nullopt)
                  .value_or(GetUsualChoice()));
  return reason
             ? DescribeNoTab(*reason,
                             base::UTF8ToUTF16(GetProgramName(choice.program)))
             : std::u16string();
}

AiAgentsHandler::UsedProfile AiAgentsHandler::GetUsedProfile() {
  const AgentSettings& settings = GetAgents()->settings();
  const base::DictValue* const used = GetInSpace();
  if (const std::string* const id =
          used ? used->FindString(kProfile) : nullptr) {
    if (const AgentProfile* const profile = settings.FindProfile(*id)) {
      return {.profile = profile, .id = *id};
    }
  }
  return {.profile =
              settings.FindProfile(AgentSettings::GetSpaceProfileId(space_))};
}

AgentChoice AiAgentsHandler::GetUsualChoice() {
  const AgentProfile* const profile = GetUsedProfile().profile;
  return GetAble(profile && profile->ai ? *profile->ai
                                        : GetConversation()->GetChoice());
}

AgentChoice AiAgentsHandler::GetAble(const AgentChoice& choice) {
  const AgentChoice available = GetService()->GetAvailable(choice);
  if (CanUseBrowser(available.program)) {
    return available;
  }
  const std::vector<AgentProgram> programs = GetService()->GetPrograms();
  const auto able = std::ranges::find_if(programs, &CanUseBrowser);
  return able == programs.end() ? available : AgentChoice{.program = *able};
}

const base::DictValue* AiAgentsHandler::GetInSpace() {
  const base::DictValue* const spaces = Profile::FromWebUI(web_ui())
                                            ->GetPrefs()
                                            ->GetDict(kAiAgentModePref)
                                            .FindDict(kSpaces);
  return spaces ? spaces->FindDict(space_) : nullptr;
}

void AiAgentsHandler::SetInSpace(std::string_view key,
                                 std::optional<base::Value> value) {
  const SpacesService* const service =
      SpacesServiceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
  if (!service) {
    return;
  }
  ScopedDictPrefUpdate update(Profile::FromWebUI(web_ui())->GetPrefs(),
                              kAiAgentModePref);
  base::DictValue& spaces = *update->EnsureDict(kSpaces);
  // The ones that don't exist anymore.
  base::DictValue left;
  for (auto [id, used] : spaces) {
    if (service->GetIndex(id)) {
      left.Set(id, used.Clone());
    }
  }
  spaces = std::move(left);
  base::DictValue& used = *spaces.EnsureDict(space_);
  if (value) {
    used.Set(key, std::move(*value));
  } else {
    used.Remove(key);
  }
}

base::DictValue AiAgentsHandler::GetState() {
  AgentsService* const agents = GetAgents();
  AiService* const service = GetService();
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
  const std::optional<size_t> index =
      spaces ? spaces->GetIndex(space_) : std::nullopt;
  if (!agents || !service || !index) {
    return base::DictValue();
  }
  base::ListValue able;
  for (const AgentProgram program : service->GetPrograms()) {
    if (CanUseBrowser(program)) {
      able.Append(GetProgramId(program));
    }
  }
  const base::DictValue* const used = GetInSpace();
  const AgentMode mode = GetMode();
  const base::DictValue* const changed =
      used ? used->FindDict(kChoice) : nullptr;
  const std::optional<AgentChoice> choice =
      changed ? AgentChoice::FromValue(*changed) : std::nullopt;
  return base::DictValue()
      .Set("space", space_)
      .Set("spaceName", spaces->GetDisplayName(*index))
      .Set("hasStarted", Profile::FromWebUI(web_ui())
                             ->GetPrefs()
                             ->GetDict(kAiAgentModePref)
                             .FindBool(kStarted)
                             .value_or(false))
      .Set("profiles", DescribeProfiles(mode == AgentMode::kSupervised))
      .Set("profile", GetUsedProfile().id)
      .Set("mode", GetAgentModeName(mode))
      .Set("choice", (choice ? GetAble(*choice) : GetUsualChoice()).ToValue())
      .Set("isChanged", choice.has_value())
      .Set("programs", std::move(able))
      .Set("limit",
           l10n_util::GetPluralStringFUTF16(IDS_MUNKIN_AGENTS_TASK_LIMIT,
                                            agents->settings().max_agents()))
      .Set("live", DescribeLiveTask())
      .Set("others", DescribeOthers());
}

base::Value AiAgentsHandler::DescribeLiveTask() {
  Conversation* const conversation = GetConversation();
  if (!conversation || !conversation->HasLiveTask()) {
    return base::Value();
  }
  base::DictValue live =
      base::DictValue()
          .Set("state", "working")
          .Set("step",
               l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_TASK_STARTING))
          .Set("canSee", false);
  Agent* const agent = GetAgent();
  if (!agent || !agent->HasStarted()) {
    return base::Value(std::move(live));
  }

  AgentPage* const page = agent->GetCurrentPage();
  const AgentQuestion* const question = agent->questions().pending();
  const AgentStep* const last = FindLastDone(agent->steps().all());
  const std::string_view state = page && page->helper() ? "control"
                                 : question             ? "asks"
                                 : agent->is_paused()   ? "paused"
                                                        : "working";
  GURL url = page ? page->web_contents()->GetVisibleURL() : GURL();
  if (!url.SchemeIsHTTPOrHTTPS()) {
    url = last
              ? GURL(base::StrCat({url::kHttpsScheme, "://", last->entry.site}))
              : GURL();
  }
  live.Set("state", state);
  // The others already say it.
  live.Set("step", state == "working" ? DescribeNow(*agent)
                   : last             ? DescribeStep(last->entry)
                                      : std::u16string());
  live.Set("canSee", true);
  live.Set("isPaused", agent->order() == Agent::Order::kWait);
  if (url.is_valid()) {
    live.Set("url", url.spec());
    live.Set("site",
             url_formatter::FormatUrlForSecurityDisplay(
                 url, url_formatter::SchemeDisplay::OMIT_HTTP_AND_HTTPS));
  }
  if (question) {
    live.Set("question", DescribeQuestionOf(*agent, *question));
  }
  return base::Value(std::move(live));
}

base::DictValue AiAgentsHandler::DescribeQuestionOf(
    Agent& agent,
    const AgentQuestion& pending) {
  const AgentQuestion question = *FindQuestion(pending.id);
  const QuestionText text =
      DescribeQuestion(Profile::FromWebUI(web_ui()), question);
  const AgentProfile* const profile = agent.GetProfile();
  const bool has_page = !!agent.pages().Find(question.page);
  const QuestionButtons buttons = GetQuestionButtons(
      question, profile ? profile->name : std::string(), has_page,
      /*is_own=*/true);
  base::ListValue warnings;
  for (const std::u16string& warning : text.warnings) {
    warnings.Append(warning);
  }
  return base::DictValue()
      .Set("id", question.id)
      .Set("sentence", SplitSentence(text))
      .Set("quote", text.quote)
      .Set("warnings", std::move(warnings))
      .Set("file", text.file)
      .Set("fileDetails", text.file_details)
      .Set("reason", text.reason)
      .Set("buttons", DescribeButtons(buttons.buttons))
      .Set("lasting", DescribeButtons(buttons.lasting))
      .Set("hasPage", has_page);
}

AgentMode AiAgentsHandler::GetMode() {
  const base::DictValue* const used = GetInSpace();
  const std::string* const mode = used ? used->FindString(kMode) : nullptr;
  return mode ? FindAgentMode(*mode).value_or(AgentMode::kSupervised)
              : AgentMode::kSupervised;
}

base::ListValue AiAgentsHandler::DescribeProfiles(bool is_supervised) {
  const AgentSettings& settings = GetAgents()->settings();
  const SpacesService& spaces =
      *SpacesServiceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
  base::ListValue profiles;
  const auto add = [&](std::string_view id, std::u16string name,
                       const AgentProfile& profile) {
    profiles.Append(
        base::DictValue()
            .Set("id", id)
            .Set("name", std::move(name))
            .Set("hint", DescribeProfile(profile, spaces, is_supervised)));
  };
  // It's made the first time that it's needed.
  AgentProfile only_space;
  only_space.spaces[space_].access = SpaceAccess::kAct;
  const AgentProfile* const made =
      settings.FindProfile(AgentSettings::GetSpaceProfileId(space_));
  add("", l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_TASK_ONLY_SPACE),
      made ? *made : only_space);
  for (const AgentProfile& profile : settings.profiles()) {
    if (!AgentSettings::IsSpaceProfileId(profile.id)) {
      add(profile.id, base::UTF8ToUTF16(profile.name), profile);
    }
  }
  return profiles;
}

base::ListValue AiAgentsHandler::DescribeOthers() {
  const SpacesService& spaces =
      *SpacesServiceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
  base::ListValue others;
  for (const auto& [space, conversation] : GetService()->GetLiveTasks()) {
    const std::optional<size_t> index = spaces.GetIndex(space);
    if (space == space_ || !index) {
      continue;
    }
    const Agent* const agent =
        conversation->task() ? conversation->task()->GetAgent() : nullptr;
    const bool asks = agent && agent->questions().pending();
    others.Append(
        base::DictValue()
            .Set("space", space)
            .Set("asks", asks)
            .Set("text", l10n_util::GetStringFUTF16(
                             asks ? IDS_MUNKIN_AGENTS_TASK_ASKS_THERE
                                  : IDS_MUNKIN_AGENTS_TASK_WORKS_THERE,
                             base::UTF8ToUTF16(GetProgramName(
                                 conversation->GetTaskProgram())),
                             spaces.GetDisplayName(*index))));
  }
  return others;
}

void AiAgentsHandler::SendState() {
  BrowserWindowInterface* const browser = GetBrowser();
  if (!browser) {
    return;
  }
  if (SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(browser->GetProfile())) {
    space_ = spaces->GetOrCreate(browser)->active_space();
  }
  if (base::DictValue state = GetState(); state != sent_) {
    sent_ = std::move(state);
    FireWebUIListener("agents", sent_);
  }
}

std::optional<AgentQuestion> AiAgentsHandler::FindQuestion(int id) {
  const Agent* const agent = GetAgent();
  const AgentQuestion* const pending =
      agent ? agent->questions().pending() : nullptr;
  if (!pending || pending->id != id) {
    return std::nullopt;
  }
  AgentQuestion question = *pending;
  if (chosen_file_.first == id) {
    question.file = chosen_file_.second;
    question.size = std::nullopt;
  }
  return question;
}

void AiAgentsHandler::ChooseFileFor(int question) {
  ChooseFile(Profile::FromWebUI(web_ui()),
             web_ui()->GetWebContents()->GetTopLevelNativeWindow(),
             IDS_MUNKIN_AGENTS_ASK_CHOOSE,
             base::BindOnce(
                 [](base::WeakPtr<AiAgentsHandler> handler, int question,
                    const base::FilePath& file) {
                   if (handler) {
                     // It shows it before it goes.
                     handler->chosen_file_ = {question, file};
                     handler->SendState();
                   }
                 },
                 weak_factory_.GetWeakPtr(), question));
}

BrowserWindowInterface* AiAgentsHandler::GetBrowser() {
  return webui::GetBrowserWindowInterface(web_ui()->GetWebContents());
}

AiService* AiAgentsHandler::GetService() {
  return AiServiceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
}

Conversation* AiAgentsHandler::GetConversation() {
  AiService* const service = GetService();
  return service ? &service->GetConversation(space_) : nullptr;
}

AgentsService* AiAgentsHandler::GetAgents() {
  AiService* const service = GetService();
  return service ? service->GetAgents() : nullptr;
}

AgentsPresence* AiAgentsHandler::GetPresence() {
  return AgentsPresenceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
}

Agent* AiAgentsHandler::GetAgent() {
  Conversation* const conversation = GetConversation();
  return conversation && conversation->task() ? conversation->task()->GetAgent()
                                              : nullptr;
}

}  // namespace munkin
