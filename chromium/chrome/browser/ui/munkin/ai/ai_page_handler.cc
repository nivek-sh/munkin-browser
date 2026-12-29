// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_page_handler.h"

#include <optional>
#include <set>
#include <utility>

#include "base/functional/bind.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/browser/ui/munkin/ai/browser_actions.h"
#include "chrome/browser/ui/munkin/ai/conversation.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "ui/views/layout/munkin_corners.h"
#include "url/gurl.h"

namespace munkin {

namespace {

base::DictValue DescribeTab(tabs::TabInterface* tab) {
  content::WebContents* const contents = tab->GetContents();
  return base::DictValue()
      .Set("tab", tab->GetHandle().raw_value())
      .Set("title", contents->GetTitle())
      .Set("url", contents->GetLastCommittedURL().spec());
}

base::DictValue DescribeChoice(const AgentChoice& choice) {
  return base::DictValue()
      .Set("program", GetProgramId(choice.program))
      .Set("model", choice.model)
      .Set("effort", choice.effort);
}

std::optional<AgentChoice> ReadChoice(const base::Value& value) {
  const base::DictValue* const dict = value.GetIfDict();
  const std::string* const id = dict ? dict->FindString("program") : nullptr;
  const std::optional<AgentProgram> program =
      GetProgramFromId(id ? *id : std::string());
  if (!program) {
    return std::nullopt;
  }
  const std::string* const model = dict->FindString("model");
  const std::string* const effort = dict->FindString("effort");
  return AgentChoice{.program = *program,
                     .model = model ? *model : std::string(),
                     .effort = effort ? *effort : std::string()};
}

}  // namespace

AiPageHandler::AiPageHandler() = default;
AiPageHandler::~AiPageHandler() = default;

void AiPageHandler::RegisterMessages() {
  const auto add = [&](std::string_view message,
                       void (AiPageHandler::*handle)(const base::ListValue&)) {
    web_ui()->RegisterMessageCallback(
        message, base::BindRepeating(handle, base::Unretained(this)));
  };
  add("getState", &AiPageHandler::HandleGetState);
  add("getModels", &AiPageHandler::HandleGetModels);
  add("getTabs", &AiPageHandler::HandleGetTabs);
  add("ask", &AiPageHandler::HandleAsk);
  add("stop", &AiPageHandler::HandleStop);
  add("clear", &AiPageHandler::HandleClear);
  add("setChoice", &AiPageHandler::HandleSetChoice);
  add("apply", &AiPageHandler::HandleApply);
  add("openLink", &AiPageHandler::HandleOpenLink);
  add("close", &AiPageHandler::HandleClose);
}

void AiPageHandler::OnJavascriptAllowed() {
  BrowserWindowInterface* const browser = GetBrowser();
  AiService* const service = GetService();
  if (!browser || !service) {
    return;
  }
  service_observation_.Observe(service);
  active_tab_subscription_ =
      browser->RegisterActiveTabDidChange(base::BindRepeating(
          &AiPageHandler::OnActiveTabChanged, base::Unretained(this)));
  if (SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(browser->GetProfile())) {
    if (WindowSpaces* const window = spaces->GetOrCreate(browser)) {
      space_ = window->active_space();
      spaces_subscription_ = window->RegisterChanged(base::BindRepeating(
          &AiPageHandler::OnSpacesChanged, base::Unretained(this)));
    }
  }
  OnActiveTabChanged(browser);
}

void AiPageHandler::OnJavascriptDisallowed() {
  service_observation_.Reset();
  active_tab_subscription_ = {};
  spaces_subscription_ = {};
  weak_factory_.InvalidateWeakPtrs();
  Observe(nullptr);
}

void AiPageHandler::TitleWasSet(content::NavigationEntry* entry) {
  SendPage();
}

void AiPageHandler::PrimaryPageChanged(content::Page& page) {
  SendPage();
}

void AiPageHandler::OnColorProviderChanged() {
  // Both pages take their colors from the window.
  FireWebUIListener("colors");
}

void AiPageHandler::OnConversationChanged(const std::string& space) {
  if (space == space_) {
    SendState();
  }
}

void AiPageHandler::OnAnswerChanged(const std::string& space,
                                    const base::DictValue& answer) {
  if (space == space_) {
    FireWebUIListener("answer", answer);
  }
}

void AiPageHandler::OnAvailabilityChanged() {
  SendState();
}

void AiPageHandler::HandleGetState(const base::ListValue& args) {
  AllowJavascript();
  ResolveJavascriptCallback(args[0], GetState());
}

void AiPageHandler::HandleGetModels(const base::ListValue& args) {
  AllowJavascript();
  const std::optional<AgentChoice> choice = ReadChoice(args[1]);
  AiService* const service = GetService();
  if (choice && service) {
    service->GetModels(*choice, base::BindOnce(&AiPageHandler::SendModels,
                                               weak_factory_.GetWeakPtr(),
                                               args[0].GetString()));
  }
}

void AiPageHandler::HandleGetTabs(const base::ListValue& args) {
  AllowJavascript();
  base::ListValue tabs;
  std::string selection;
  if (BrowserWindowInterface* const browser = GetBrowser()) {
    for (tabs::TabInterface* const tab : GetTabsToShare(browser)) {
      tabs.Append(DescribeTab(tab));
    }
    selection = GetSelection(browser->GetActiveTabInterface());
  }
  ResolveJavascriptCallback(args[0],
                            base::DictValue()
                                .Set("tabs", std::move(tabs))
                                .Set("hasSelection", !selection.empty()));
}

void AiPageHandler::HandleAsk(const base::ListValue& args) {
  BrowserWindowInterface* const browser = GetBrowser();
  Conversation* const conversation = GetConversation();
  if (!browser || !conversation) {
    return;
  }
  const base::DictValue& question = args[0].GetDict();
  Conversation::Attachments attachments;
  if (const base::ListValue* const tabs = question.FindList("tabs")) {
    for (const base::Value& tab : *tabs) {
      attachments.pages.emplace_back(tab.GetInt());
    }
  }
  attachments.selection = question.FindBool("selection").value_or(false);
  attachments.tab_list = question.FindBool("tabList").value_or(false);
  attachments.is_retry = question.FindBool("isRetry").value_or(false);
  conversation->Ask(browser, *question.FindString("text"), attachments);
}

void AiPageHandler::HandleStop(const base::ListValue& args) {
  if (Conversation* const conversation = GetConversation()) {
    conversation->Stop();
  }
}

void AiPageHandler::HandleClear(const base::ListValue& args) {
  if (Conversation* const conversation = GetConversation()) {
    conversation->Clear();
  }
}

void AiPageHandler::HandleSetChoice(const base::ListValue& args) {
  const std::optional<AgentChoice> choice = ReadChoice(args[0]);
  Conversation* const conversation = GetConversation();
  if (!choice || !conversation) {
    return;
  }
  if (args[1].GetBool()) {
    GetService()->SetDefaultChoice(*choice);
    conversation->SetChoice(std::nullopt);
  } else {
    conversation->SetChoice(*choice);
  }
}

void AiPageHandler::HandleApply(const base::ListValue& args) {
  BrowserWindowInterface* const browser = GetBrowser();
  Conversation* const conversation = GetConversation();
  if (!browser || !conversation) {
    return;
  }
  std::set<size_t> indices;
  for (const base::Value& index : args[0].GetList()) {
    if (index.GetInt() >= 0) {
      indices.insert(index.GetInt());
    }
  }
  // It may close the window, and this with it.
  conversation->Apply(browser, indices);
}

void AiPageHandler::HandleOpenLink(const base::ListValue& args) {
  const GURL url(args[0].GetString());
  BrowserWindowInterface* const browser = GetBrowser();
  if (browser && url.SchemeIsHTTPOrHTTPS()) {
    NavigateParams params(browser, url, ui::PAGE_TRANSITION_LINK);
    params.disposition = WindowOpenDisposition::kNewForegroundTab;
    Navigate(&params);
  }
}

void AiPageHandler::HandleClose(const base::ListValue& args) {
  BrowserWindowInterface* const browser = GetBrowser();
  if (AiColumn* const column = browser ? AiColumn::From(browser) : nullptr) {
    column->SetOpen(false);
  }
}

void AiPageHandler::OnActiveTabChanged(BrowserWindowInterface* browser) {
  tabs::TabInterface* const tab = browser->GetActiveTabInterface();
  Observe(tab ? tab->GetContents() : nullptr);
  SendPage();
}

void AiPageHandler::OnSpacesChanged() {
  BrowserWindowInterface* const browser = GetBrowser();
  if (!browser) {
    return;
  }
  const std::string& space =
      SpacesServiceFactory::GetForProfile(browser->GetProfile())
          ->GetOrCreate(browser)
          ->active_space();
  if (space_ != space) {
    space_ = space;
    SendState();
  }
}

base::DictValue AiPageHandler::GetState() {
  AiService* const service = GetService();
  Conversation* const conversation = GetConversation();
  if (!service || !conversation) {
    return base::DictValue();
  }
  base::ListValue programs;
  for (const AgentProgram program : service->GetPrograms()) {
    programs.Append(base::DictValue()
                        .Set("id", GetProgramId(program))
                        .Set("name", GetProgramName(program)));
  }
  return base::DictValue()
      .Set("space", space_)
      .Set("messages", conversation->messages().Clone())
      .Set("isBusy", conversation->is_busy())
      .Set("programs", std::move(programs))
      .Set("choice", DescribeChoice(conversation->GetChoice()))
      .Set("defaultChoice", DescribeChoice(service->GetDefaultChoice()))
      .Set("page", GetPage())
      .Set("roundness", GetCornerRadius(100) / 100.0);
}

base::Value AiPageHandler::GetPage() {
  BrowserWindowInterface* const browser = GetBrowser();
  tabs::TabInterface* const tab =
      browser ? browser->GetActiveTabInterface() : nullptr;
  return tab && CanSharePage(tab->GetContents()->GetLastCommittedURL())
             ? base::Value(DescribeTab(tab))
             : base::Value();
}

void AiPageHandler::SendState() {
  FireWebUIListener("state", GetState());
}

void AiPageHandler::SendPage() {
  FireWebUIListener("page", GetPage());
}

void AiPageHandler::SendModels(const std::string& callback,
                               const std::vector<AgentModel>& models) {
  base::ListValue list;
  for (const AgentModel& model : models) {
    base::ListValue efforts;
    for (const std::string& effort : model.efforts) {
      efforts.Append(effort);
    }
    list.Append(base::DictValue()
                    .Set("id", model.id)
                    .Set("name", model.name)
                    .Set("efforts", std::move(efforts))
                    .Set("defaultEffort", model.default_effort));
  }
  ResolveJavascriptCallback(base::Value(callback), list);
}

BrowserWindowInterface* AiPageHandler::GetBrowser() {
  return webui::GetBrowserWindowInterface(web_ui()->GetWebContents());
}

AiService* AiPageHandler::GetService() {
  return AiServiceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
}

Conversation* AiPageHandler::GetConversation() {
  AiService* const service = GetService();
  return service ? &service->GetConversation(space_) : nullptr;
}

}  // namespace munkin
