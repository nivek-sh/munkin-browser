// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_PAGE_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_PAGE_H_

#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

namespace content {
class BrowserContext;
class WebUI;
}  // namespace content

namespace munkin {

inline constexpr char kAiPageHost[] = "munkin-ai";
inline constexpr char kAiPageUrl[] = "chrome://munkin-ai/";

class AiPage;

class AiPageConfig : public content::DefaultWebUIConfig<AiPage> {
 public:
  AiPageConfig();

  // content::WebUIConfig:
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
};

// What the column with the AI shows: the conversation of the space that its
// window shows.
class AiPage : public content::WebUIController {
 public:
  explicit AiPage(content::WebUI* web_ui);
  AiPage(const AiPage&) = delete;
  AiPage& operator=(const AiPage&) = delete;
  ~AiPage() override;

 private:
  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_PAGE_H_
