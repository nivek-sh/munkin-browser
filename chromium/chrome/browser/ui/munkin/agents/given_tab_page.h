// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_GIVEN_TAB_PAGE_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_GIVEN_TAB_PAGE_H_

#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

namespace content {
class BrowserContext;
class WebUI;
}  // namespace content

namespace munkin {

class GivenTabPage;

class GivenTabPageConfig : public content::DefaultWebUIConfig<GivenTabPage> {
 public:
  GivenTabPageConfig();

  // content::WebUIConfig:
  bool IsWebUIEnabled(content::BrowserContext* browser_context) override;
};

// What is in a tab while an agent has its page: who has it, and how to take it
// back. If nobody has it, it goes to where the tab was.
class GivenTabPage : public content::WebUIController {
 public:
  explicit GivenTabPage(content::WebUI* web_ui);
  GivenTabPage(const GivenTabPage&) = delete;
  GivenTabPage& operator=(const GivenTabPage&) = delete;
  ~GivenTabPage() override;

 private:
  WEB_UI_CONTROLLER_TYPE_DECL();
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_GIVEN_TAB_PAGE_H_
