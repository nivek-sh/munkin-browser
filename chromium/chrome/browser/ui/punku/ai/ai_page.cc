// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/punku/ai/ai_page.h"

#include <memory>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/punku/ai/ai_page_handler.h"
#include "chrome/browser/ui/punku/ai/ai_service.h"
#include "chrome/browser/ui/webui/favicon_source.h"
#include "chrome/browser/ui/webui/theme_source.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/grit/punku_ai_resources.h"
#include "chrome/grit/punku_ai_resources_map.h"
#include "components/favicon_base/favicon_url_parser.h"
#include "components/strings/grit/components_strings.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_ui.h"
#include "content/public/browser/web_ui_data_source.h"
#include "content/public/common/url_constants.h"
#include "ui/webui/webui_util.h"

namespace punku {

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
      {"add", IDS_PUNKU_AI_ADD},
      {"addPage", IDS_PUNKU_AI_ADD_PAGE},
      {"addSelection", IDS_PUNKU_AI_ADD_SELECTION},
      {"addTabList", IDS_PUNKU_AI_ADD_TAB_LIST},
      {"applied", IDS_PUNKU_AI_APPLIED},
      {"apply", IDS_PUNKU_AI_APPLY},
      {"archiveTabs", IDS_PUNKU_AI_ARCHIVE_TABS},
      {"bookmark", IDS_PUNKU_AI_BOOKMARK},
      {"bookmarkIn", IDS_PUNKU_AI_BOOKMARK_IN},
      {"byDefault", IDS_PUNKU_AI_BY_DEFAULT},
      {"cancel", IDS_CANCEL},
      {"clear", IDS_PUNKU_AI_CLEAR},
      {"close", IDS_CLOSE},
      {"closeTabs", IDS_PUNKU_AI_CLOSE_TABS},
      {"copy", IDS_PUNKU_AI_COPY},
      {"defaultModel", IDS_PUNKU_AI_DEFAULT_MODEL},
      {"dismissed", IDS_PUNKU_AI_DISMISSED},
      {"effort", IDS_PUNKU_AI_EFFORT},
      {"effort-high", IDS_PUNKU_AI_EFFORT_HIGH},
      {"effort-low", IDS_PUNKU_AI_EFFORT_LOW},
      {"effort-max", IDS_PUNKU_AI_EFFORT_MAX},
      {"effort-medium", IDS_PUNKU_AI_EFFORT_MEDIUM},
      {"effort-minimal", IDS_PUNKU_AI_EFFORT_MINIMAL},
      {"effort-none", IDS_PUNKU_AI_EFFORT_NONE},
      {"effort-xhigh", IDS_PUNKU_AI_EFFORT_XHIGH},
      {"effortDefault", IDS_PUNKU_AI_EFFORT_DEFAULT},
      {"errorClosed", IDS_PUNKU_AI_ERROR_CLOSED},
      {"errorEmpty", IDS_PUNKU_AI_ERROR_EMPTY},
      {"errorFailed", IDS_PUNKU_AI_ERROR_FAILED},
      {"errorMissing", IDS_PUNKU_AI_ERROR_MISSING},
      {"errorNotIsolated", IDS_PUNKU_AI_ERROR_NOT_ISOLATED},
      {"errorProposal", IDS_PUNKU_AI_ERROR_PROPOSAL},
      {"group", IDS_PUNKU_AI_GROUP},
      {"groupUnnamed", IDS_PUNKU_AI_GROUP_UNNAMED},
      {"isDefault", IDS_PUNKU_AI_IS_DEFAULT},
      {"loading", IDS_PUNKU_AI_LOADING_MODELS},
      {"model", IDS_PUNKU_AI_MODEL},
      {"moveTo", IDS_PUNKU_AI_MOVE_TO},
      {"oneTab", IDS_PUNKU_AI_ONE_TAB},
      {"openPages", IDS_PUNKU_AI_OPEN_PAGES},
      {"options", IDS_PUNKU_AI_OPTIONS},
      {"otherTabs", IDS_PUNKU_AI_OTHER_TABS},
      {"placeholder", IDS_PUNKU_AI_PLACEHOLDER},
      {"program", IDS_PUNKU_AI_PROGRAM},
      {"remove", IDS_PUNKU_AI_REMOVE},
      {"removeName", IDS_PUNKU_AI_REMOVE_NAME},
      {"retry", IDS_DOWNLOAD_LINK_RETRY},
      {"selection", IDS_PUNKU_AI_SELECTION},
      {"send", IDS_PUNKU_AI_SEND},
      {"shareTabs", IDS_PUNKU_AI_SHARE_TABS},
      {"shareTabsQuestion", IDS_PUNKU_AI_SHARE_TABS_QUESTION},
      {"stop", IDS_PUNKU_AI_STOP},
      {"suggestSummary", IDS_PUNKU_AI_SUGGEST_SUMMARY},
      {"suggestTabs", IDS_PUNKU_AI_SUGGEST_TABS},
      {"tabCount", IDS_PUNKU_AI_TAB_COUNT},
      {"tabList", IDS_PUNKU_AI_TAB_LIST},
      {"thinking", IDS_PUNKU_AI_THINKING},
      {"title", IDS_PUNKU_AI_TITLE},
      {"useAlways", IDS_PUNKU_AI_USE_ALWAYS},
      {"warning", IDS_PUNKU_AI_WARNING},
  };
  source->AddLocalizedStrings(kStrings);
  webui::SetupWebUIDataSource(source, kPunkuAiResources,
                              IDR_PUNKU_AI_PUNKU_AI_HTML);
  content::URLDataSource::Add(
      profile, std::make_unique<FaviconSource>(
                   profile, chrome::FaviconUrlFormat::kFavicon2));
  content::URLDataSource::Add(profile, std::make_unique<ThemeSource>(profile));

  web_ui->AddMessageHandler(std::make_unique<AiPageHandler>());
}

AiPage::~AiPage() = default;

WEB_UI_CONTROLLER_TYPE_IMPL(AiPage)

}  // namespace punku
