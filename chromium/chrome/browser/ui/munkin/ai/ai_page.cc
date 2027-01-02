// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_page.h"

#include <memory>

#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/ai/ai_page_handler.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/webui/favicon_source.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/grit/munkin_ai_resources.h"
#include "chrome/grit/munkin_ai_resources_map.h"
#include "components/favicon_base/favicon_url_parser.h"
#include "components/strings/grit/components_strings.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/common/url_constants.h"
#include "ui/webui/webui_util.h"

#if BUILDFLAG(IS_WIN)
#include "chrome/browser/ui/munkin/ai/ai_agents_handler.h"
#endif

namespace munkin {

AiPageConfig::AiPageConfig()
    : DefaultWebUIConfig(content::kChromeUIScheme, kAiPageHost) {}

bool AiPageConfig::IsWebUIEnabled(content::BrowserContext* browser_context) {
  return AiServiceFactory::GetForProfile(
             Profile::FromBrowserContext(browser_context)) != nullptr;
}

AiPage::AiPage(content::WebUI* web_ui) : content::WebUIController(web_ui) {
  Profile* const profile = Profile::FromWebUI(web_ui);
  content::WebUIDataSource* const source =
      content::WebUIDataSource::CreateAndAdd(profile, kAiPageHost);
  static constexpr webui::LocalizedString kStrings[] = {
      {"add", IDS_MUNKIN_AI_ADD},
      {"addPage", IDS_MUNKIN_AI_ADD_PAGE},
      {"addSelection", IDS_MUNKIN_AI_ADD_SELECTION},
      {"addTabList", IDS_MUNKIN_AI_ADD_TAB_LIST},
      {"applied", IDS_MUNKIN_AI_APPLIED},
      {"apply", IDS_MUNKIN_AI_APPLY},
      {"archiveTabs", IDS_MUNKIN_AI_ARCHIVE_TABS},
      {"bookmark", IDS_MUNKIN_AI_BOOKMARK},
      {"bookmarkIn", IDS_MUNKIN_AI_BOOKMARK_IN},
      {"byDefault", IDS_MUNKIN_AI_BY_DEFAULT},
      {"cancel", IDS_CANCEL},
      {"clear", IDS_MUNKIN_AI_CLEAR},
      {"close", IDS_CLOSE},
      {"closeTabs", IDS_MUNKIN_AI_CLOSE_TABS},
      {"copy", IDS_MUNKIN_AI_COPY},
      {"defaultModel", IDS_MUNKIN_AI_DEFAULT_MODEL},
      {"dismissed", IDS_MUNKIN_AI_DISMISSED},
      {"effort", IDS_MUNKIN_AI_EFFORT},
      {"effort-high", IDS_MUNKIN_AI_EFFORT_HIGH},
      {"effort-low", IDS_MUNKIN_AI_EFFORT_LOW},
      {"effort-max", IDS_MUNKIN_AI_EFFORT_MAX},
      {"effort-medium", IDS_MUNKIN_AI_EFFORT_MEDIUM},
      {"effort-minimal", IDS_MUNKIN_AI_EFFORT_MINIMAL},
      {"effort-none", IDS_MUNKIN_AI_EFFORT_NONE},
      {"effort-xhigh", IDS_MUNKIN_AI_EFFORT_XHIGH},
      {"effortDefault", IDS_MUNKIN_AI_EFFORT_DEFAULT},
      {"errorClosed", IDS_MUNKIN_AI_ERROR_CLOSED},
      {"errorEmpty", IDS_MUNKIN_AI_ERROR_EMPTY},
      {"errorFailed", IDS_MUNKIN_AI_ERROR_FAILED},
      {"errorMissing", IDS_MUNKIN_AI_ERROR_MISSING},
      {"errorNotIsolated", IDS_MUNKIN_AI_ERROR_NOT_ISOLATED},
      {"errorProposal", IDS_MUNKIN_AI_ERROR_PROPOSAL},
      {"group", IDS_MUNKIN_AI_GROUP},
      {"groupUnnamed", IDS_MUNKIN_AI_GROUP_UNNAMED},
      {"isDefault", IDS_MUNKIN_AI_IS_DEFAULT},
      {"loading", IDS_MUNKIN_AI_LOADING_MODELS},
      {"model", IDS_MUNKIN_AI_MODEL},
      {"moveTo", IDS_MUNKIN_AI_MOVE_TO},
      {"oneTab", IDS_MUNKIN_AI_ONE_TAB},
      {"openPages", IDS_MUNKIN_AI_OPEN_PAGES},
      {"options", IDS_MUNKIN_AI_OPTIONS},
      {"otherTabs", IDS_MUNKIN_AI_OTHER_TABS},
      {"placeholder", IDS_MUNKIN_AI_PLACEHOLDER},
      {"program", IDS_MUNKIN_AI_PROGRAM},
      {"remove", IDS_MUNKIN_AI_REMOVE},
      {"removeName", IDS_MUNKIN_AI_REMOVE_NAME},
      {"retry", IDS_DOWNLOAD_LINK_RETRY},
      {"picture", IDS_MUNKIN_AI_PICTURE},
      {"selection", IDS_MUNKIN_AI_SELECTION},
      {"send", IDS_MUNKIN_AI_SEND},
      {"shareTabs", IDS_MUNKIN_AI_SHARE_TABS},
      {"shareTabsQuestion", IDS_MUNKIN_AI_SHARE_TABS_QUESTION},
      {"stop", IDS_MUNKIN_AI_STOP},
      {"suggestSummary", IDS_MUNKIN_AI_SUGGEST_SUMMARY},
      {"suggestTabs", IDS_MUNKIN_AI_SUGGEST_TABS},
      {"tabCount", IDS_MUNKIN_AI_TAB_COUNT},
      {"tabList", IDS_MUNKIN_AI_TAB_LIST},
      {"taskAgain", IDS_MUNKIN_AGENTS_TASK_AGAIN},
      {"taskAllSteps", IDS_MUNKIN_AGENTS_TASK_ALL_STEPS},
      {"taskAsks", IDS_MUNKIN_AGENTS_WATCH_ASKS},
      {"taskByAgent", IDS_MUNKIN_AGENTS_TASK_BY_AGENT},
      {"taskCard", IDS_MUNKIN_AGENTS_TASK_CARD},
      {"taskChanged", IDS_MUNKIN_AGENTS_TASK_CHANGED},
      {"taskDetails", IDS_MUNKIN_AGENTS_TASK_DETAILS},
      {"taskDone", IDS_MUNKIN_AGENTS_TASK_DONE},
      {"taskDoneIn", IDS_MUNKIN_AGENTS_TASK_DONE_IN},
      {"taskFirstAccount", IDS_MUNKIN_AGENTS_TASK_FIRST_ACCOUNT},
      {"taskFirstAsks", IDS_MUNKIN_AGENTS_TASK_FIRST_ASKS},
      {"taskFirstBody", IDS_MUNKIN_AGENTS_TASK_FIRST_BODY},
      {"taskFirstNot", IDS_MUNKIN_AGENTS_TASK_FIRST_NOT},
      {"taskFirstSites", IDS_MUNKIN_AGENTS_TASK_FIRST_SITES},
      {"taskFirstSpace", IDS_MUNKIN_AGENTS_TASK_FIRST_SPACE},
      {"taskFirstStart", IDS_MUNKIN_AGENTS_TASK_FIRST_START},
      {"taskFirstTitle", IDS_MUNKIN_AGENTS_TASK_FIRST_TITLE},
      {"taskGave", IDS_MUNKIN_AGENTS_TASK_GAVE},
      {"taskGive", IDS_MUNKIN_AGENTS_TASK_GIVE},
      {"taskGiveThis", IDS_MUNKIN_AGENTS_TASK_GIVE_THIS},
      {"taskGo", IDS_MUNKIN_AGENTS_TASK_GO},
      {"taskInControl", IDS_MUNKIN_AGENTS_WATCH_IN_CONTROL},
      {"taskJump", IDS_MUNKIN_AGENTS_TASK_JUMP},
      {"taskLimitHelp", IDS_MUNKIN_AGENTS_TASK_LIMIT_HELP},
      {"taskMarkAllowed", IDS_MUNKIN_AGENTS_HISTORY_FULL},
      {"taskMarkFailure", IDS_MUNKIN_AGENTS_HISTORY_FAILURE},
      {"taskMarkFile", IDS_MUNKIN_AGENTS_HISTORY_FILE},
      {"taskMarkQuestion", IDS_MUNKIN_AGENTS_HISTORY_QUESTION},
      {"supervision", IDS_MUNKIN_AGENTS_MODE},
      {"supervisionAuto", IDS_MUNKIN_AGENTS_MODE_AUTO},
      {"supervisionAutoHelp", IDS_MUNKIN_AGENTS_MODE_AUTO_HELP},
      {"supervisionBrowse", IDS_MUNKIN_AGENTS_MODE_BROWSE},
      {"supervisionBrowseHelp", IDS_MUNKIN_AGENTS_MODE_BROWSE_HELP},
      {"supervisionFull", IDS_MUNKIN_AGENTS_MODE_FULL},
      {"supervisionFullHelp", IDS_MUNKIN_AGENTS_MODE_FULL_HELP},
      {"supervisionSupervised", IDS_MUNKIN_AGENTS_MODE_SUPERVISED},
      {"supervisionSupervisedHelp", IDS_MUNKIN_AGENTS_MODE_SUPERVISED_HELP},
      {"taskMode", IDS_MUNKIN_AGENTS_TASK_MODE},
      {"taskModeAgent", IDS_MUNKIN_AGENTS_TASK_MODE_AGENT},
      {"taskModeAgentHelp", IDS_MUNKIN_AGENTS_TASK_MODE_AGENT_HELP},
      {"taskModeAsk", IDS_MUNKIN_AGENTS_TASK_MODE_ASK},
      {"taskModeAskHelp", IDS_MUNKIN_AGENTS_TASK_MODE_ASK_HELP},
      {"taskMore", IDS_MUNKIN_AGENTS_TASK_MORE},
      {"taskNoSite", IDS_MUNKIN_AGENTS_HISTORY_NO_SITE},
      {"taskNoProfile", IDS_MUNKIN_AGENTS_TASK_NO_PROFILE},
      {"taskNoProgram", IDS_MUNKIN_AGENTS_TASK_NO_PROGRAM},
      {"taskNoProgramHelp", IDS_MUNKIN_AGENTS_TASK_NO_PROGRAM_HELP},
      {"taskNotIsolated", IDS_MUNKIN_AGENTS_TASK_NOT_ISOLATED},
      {"taskNotYet", IDS_MUNKIN_AGENTS_TASK_NOT_YET},
      {"taskNotableSteps", IDS_MUNKIN_AGENTS_TASK_NOTABLE_STEPS},
      {"taskNote", IDS_MUNKIN_AGENTS_TASK_NOTE},
      {"taskNothingNotable", IDS_MUNKIN_AGENTS_TASK_NOTHING_NOTABLE},
      {"taskNowAsks", IDS_MUNKIN_AGENTS_WATCH_NOW_ASKS},
      {"taskNowPaused", IDS_MUNKIN_AGENTS_WATCH_NOW_PAUSED},
      {"taskOff", IDS_MUNKIN_AGENTS_TASK_OFF},
      {"taskOffHelp", IDS_MUNKIN_AGENTS_TASK_OFF_HELP},
      {"taskOnlySpaceShort", IDS_MUNKIN_AGENTS_TASK_ONLY_SPACE_SHORT},
      {"taskOpenRun", IDS_MUNKIN_AGENTS_TASK_OPEN_RUN},
      {"taskOptions", IDS_MUNKIN_AGENTS_TASK_OPTIONS},
      {"taskOtherProfile", IDS_MUNKIN_AGENTS_TASK_OTHER_PROFILE},
      {"taskOtherProvider", IDS_MUNKIN_AGENTS_TASK_OTHER_PROVIDER},
      {"taskPagesClosed", IDS_MUNKIN_AGENTS_TASK_PAGES_CLOSED},
      {"taskPause", IDS_MUNKIN_AGENTS_WATCH_PAUSE},
      {"taskPlaceholder", IDS_MUNKIN_AGENTS_TASK_PLACEHOLDER},
      {"taskProfile", IDS_MUNKIN_AGENTS_TASK_PROFILE},
      {"taskProfiles", IDS_MUNKIN_AGENTS_TASK_PROFILES},
      {"taskReset", IDS_MUNKIN_AGENTS_TASK_RESET},
      {"taskResume", IDS_MUNKIN_AGENTS_WATCH_RESUME},
      {"taskSee", IDS_MUNKIN_AGENTS_WATCH_SEE},
      {"taskSeeAgents", IDS_MUNKIN_AGENTS_TASK_SEE_AGENTS},
      {"taskSeeHelp", IDS_MUNKIN_AGENTS_TASK_SEE_HELP},
      {"taskSeePage", IDS_MUNKIN_AGENTS_ASK_SEE},
      {"taskSend", IDS_MUNKIN_AGENTS_TASK_SEND},
      {"taskSendHelp", IDS_MUNKIN_AGENTS_TASK_SEND_HELP},
      {"taskSteps", IDS_MUNKIN_AGENTS_WATCH_STEPS},
      {"taskStop", IDS_MUNKIN_AGENTS_WATCH_STOP},
      {"taskStopped", IDS_MUNKIN_AGENTS_TASK_STOPPED},
      {"taskSuggestOpinions", IDS_MUNKIN_AGENTS_TASK_SUGGEST_OPINIONS},
      {"taskSuggestPrice", IDS_MUNKIN_AGENTS_TASK_SUGGEST_PRICE},
      {"taskSummarized", IDS_MUNKIN_AGENTS_TASK_SUMMARIZED},
      {"taskTurnOn", IDS_MUNKIN_AGENTS_TASK_TURN_ON},
      {"taskUnfinished", IDS_MUNKIN_AGENTS_TASK_UNFINISHED},
      {"taskWhichSteps", IDS_MUNKIN_AGENTS_TASK_WHICH_STEPS},
      {"taskWorking", IDS_MUNKIN_AGENTS_TASK_WORKING},
      {"thinking", IDS_MUNKIN_AI_THINKING},
      {"title", IDS_MUNKIN_AI_TITLE},
      {"useAlways", IDS_MUNKIN_AI_USE_ALWAYS},
      {"warning", IDS_MUNKIN_AI_WARNING},
  };
  source->AddLocalizedStrings(kStrings);
  webui::SetupWebUIDataSource(source, kMunkinAiResources,
                              IDR_MUNKIN_AI_MUNKIN_AI_HTML);
  content::URLDataSource::Add(
      profile, std::make_unique<FaviconSource>(
                   profile, chrome::FaviconUrlFormat::kFavicon2));
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));

  web_ui->AddMessageHandler(std::make_unique<AiPageHandler>());
#if BUILDFLAG(IS_WIN)
  web_ui->AddMessageHandler(std::make_unique<AiAgentsHandler>());
#endif
}

AiPage::~AiPage() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(AiPage)

}  // namespace munkin
