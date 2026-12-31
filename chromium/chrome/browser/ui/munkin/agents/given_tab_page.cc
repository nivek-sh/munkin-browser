// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/given_tab_page.h"

#include <memory>
#include <string>
#include <utility>

#include "base/callback_list.h"
#include "base/containers/adapters.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/given_tab_mark.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/agents/agents_presence.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/grit/munkin_ai_resources.h"
#include "chrome/grit/munkin_ai_resources_map.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "content/public/common/url_constants.h"
#include "net/base/url_util.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/webui/webui_util.h"
#include "url/gurl.h"

namespace munkin {

namespace {

class Handler : public content::WebUIMessageHandler,
                public content::WebContentsObserver {
 public:
  explicit Handler(AgentsService* service) : service_(service->GetWeakPtr()) {}

 private:
  // content::WebUIMessageHandler:
  void RegisterMessages() override {
    const auto add = [&](std::string_view message,
                         void (Handler::*handle)(const base::ListValue&)) {
      web_ui()->RegisterMessageCallback(
          message, base::BindRepeating(handle, base::Unretained(this)));
    };
    add("getGivenTab", &Handler::HandleGetGivenTab);
    add("seeGivenTab", &Handler::HandleSee);
    add("answerGivenTab", &Handler::HandleAnswer);
    add("takeGivenTabBack", &Handler::HandleTakeBack);
  }
  void OnJavascriptAllowed() override {
    activity_subscription_ = service_->RegisterActivity(
        base::BindRepeating(&Handler::SendState, base::Unretained(this)));
    Observe(web_ui()->GetWebContents());
  }
  void OnJavascriptDisallowed() override {
    activity_subscription_ = {};
    Observe(nullptr);
  }

  // content::WebContentsObserver:
  void OnColorProviderChanged() override { FireWebUIListener("colors"); }

  void HandleGetGivenTab(const base::ListValue& args) {
    if (!service_) {
      return;
    }
    if (!GetGivenPage().page) {
      Leave();
      return;
    }
    AllowJavascript();
    ResolveJavascriptCallback(args[0], GetState());
  }

  void HandleSee(const base::ListValue& args) {
    if (const AgentsService::GivenPage given = GetGivenPage(); given.page) {
      GetPresence()->ShowPage(*given.agent, given.page->id());
    }
  }

  void HandleAnswer(const base::ListValue& args) {
    const AgentsService::GivenPage given = GetGivenPage();
    if (const AgentQuestion* const question =
            given.agent ? given.agent->questions().pending() : nullptr) {
      GetPresence()->ShowQuestion(question->id);
    }
  }

  void HandleTakeBack(const base::ListValue& args) {
    // Later, because this goes away with its page.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&Handler::TakeBack, weak_factory_.GetWeakPtr()));
  }

  void TakeBack() {
    if (const AgentsService::GivenPage given = GetGivenPage(); given.page) {
      given.agent->pages().ReturnTab(*given.page, MakeTakenBackError());
    }
  }

  // Goes to where the tab was, because the browser has closed since then, for
  // example.
  void Leave() {
    std::string address;
    content::NavigationController& controller =
        web_ui()->GetWebContents()->GetController();
    content::NavigationEntry* const entry = controller.GetLastCommittedEntry();
    if (!entry || !net::GetValueForKeyInQuery(
                      entry->GetURL(), kGivenTabUrlParameter, &address)) {
      return;
    }
    const GURL url(address);
    if (url.SchemeIsHTTPOrHTTPS()) {
      content::NavigationController::LoadURLParams params(url);
      params.should_replace_current_entry = true;
      controller.LoadURLWithParams(params);
    }
  }

  AgentsService::GivenPage GetGivenPage() {
    return service_ ? service_->FindGivenPage(web_ui()->GetWebContents())
                    : AgentsService::GivenPage();
  }

  AgentsPresence* GetPresence() {
    return AgentsPresenceFactory::GetForProfile(Profile::FromWebUI(web_ui()));
  }

  base::DictValue GetState() {
    const AgentsService::GivenPage given = GetGivenPage();
    if (!given.page) {
      return base::DictValue();
    }
    Agent& agent = *given.agent;
    base::DictValue state =
        base::DictValue()
            .Set("title", given.page->web_contents()->GetTitle())
            .Set("heading",
                 l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_GIVEN_TITLE,
                                            GetAgentName(agent)))
            // The one of the column has been asked at the same time.
            .Set("hasOrder", service_->settings().IsOwnProgram(agent.program()))
            .Set("asks", !!agent.questions().pending())
            .Set("roundness", GetCornerRadius(100) / 100.0);
    if (agent.questions().pending() || agent.is_paused() ||
        given.page->helper()) {
      state.Set("now", DescribeNow(agent));
      return state;
    }
    for (const AgentStep& step : base::Reversed(agent.steps().all())) {
      if (step.page == given.page->id() && step.entry.tool != kGivenTab) {
        state.Set("now", DescribeStep(step.entry));
        state.Set("time", step.entry.time.InMillisecondsFSinceUnixEpoch());
        break;
      }
    }
    return state;
  }

  void SendState() {
    if (base::DictValue state = GetState(); !state.empty()) {
      FireWebUIListener("given-tab", state);
    }
  }

  const base::WeakPtr<AgentsService> service_;
  base::CallbackListSubscription activity_subscription_;
  base::WeakPtrFactory<Handler> weak_factory_{this};
};

}  // namespace

GivenTabPageConfig::GivenTabPageConfig()
    : DefaultWebUIConfig(content::kChromeUIScheme, kGivenTabHost) {}

bool GivenTabPageConfig::IsWebUIEnabled(
    content::BrowserContext* browser_context) {
  return AgentsServiceFactory::GetForProfile(
             Profile::FromBrowserContext(browser_context)) != nullptr;
}

GivenTabPage::GivenTabPage(content::WebUI* web_ui)
    : content::WebUIController(web_ui) {
  Profile* const profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* const source =
      content::WebUIDataSource::CreateAndAdd(profile, kGivenTabHost);
  static constexpr webui::LocalizedString kStrings[] = {
      {"answer", IDS_MUNKIN_AGENTS_WATCH_ANSWER},
      {"see", IDS_MUNKIN_AGENTS_WATCH_SEE},
      {"takeBack", IDS_MUNKIN_AGENTS_GIVE_BACK},
      {"tellIt", IDS_MUNKIN_AGENTS_GIVEN_TELL},
      {"working", IDS_MUNKIN_AGENTS_TASK_WORKING},
  };
  source->AddLocalizedStrings(kStrings);
  webui::SetupWebUIDataSource(source, kMunkinAiResources,
                              IDR_MUNKIN_AI_GIVEN_TAB_HTML);
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));
  web_ui->AddMessageHandler(
      std::make_unique<Handler>(AgentsServiceFactory::GetForProfile(profile)));
}

GivenTabPage::~GivenTabPage() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(GivenTabPage)

}  // namespace munkin
