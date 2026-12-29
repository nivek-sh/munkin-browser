// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_PAGE_HANDLER_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_PAGE_HANDLER_H_

#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/values.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_ui_message_handler.h"

class BrowserWindowInterface;

namespace munkin {

class Conversation;

// Connects the page of the column with the conversation of the space that its
// window shows.
class AiPageHandler : public content::WebUIMessageHandler,
                      public content::WebContentsObserver,
                      public AiService::Observer {
 public:
  AiPageHandler();
  AiPageHandler(const AiPageHandler&) = delete;
  AiPageHandler& operator=(const AiPageHandler&) = delete;
  ~AiPageHandler() override;

 private:
  // content::WebUIMessageHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

  // content::WebContentsObserver, for the page that's showing in the window:
  void TitleWasSet(content::NavigationEntry* entry) override;
  void PrimaryPageChanged(content::Page& page) override;
  void OnColorProviderChanged() override;

  // AiService::Observer:
  void OnConversationChanged(const std::string& space) override;
  void OnAnswerChanged(const std::string& space,
                       const base::DictValue& answer) override;
  void OnAvailabilityChanged() override;

  void HandleGetState(const base::ListValue& args);
  void HandleGetModels(const base::ListValue& args);
  void HandleGetTabs(const base::ListValue& args);
  void HandleAsk(const base::ListValue& args);
  void HandleStop(const base::ListValue& args);
  void HandleClear(const base::ListValue& args);
  void HandleSetChoice(const base::ListValue& args);
  void HandleApply(const base::ListValue& args);
  void HandleOpenLink(const base::ListValue& args);
  void HandleClose(const base::ListValue& args);

  // Follows the page that's showing in `browser`.
  void OnActiveTabChanged(BrowserWindowInterface* browser);
  void OnSpacesChanged();

  base::DictValue GetState();
  // The page that's showing, or none if it can't be shared.
  base::Value GetPage();
  void SendState();
  void SendPage();

  void SendModels(const std::string& callback,
                  const std::vector<AgentModel>& models);

  // All of these return null if the window is going away.
  BrowserWindowInterface* GetBrowser();
  AiService* GetService();
  Conversation* GetConversation();

  std::string space_;
  base::ScopedObservation<AiService, AiService::Observer> service_observation_{
      this};
  base::CallbackListSubscription active_tab_subscription_;
  base::CallbackListSubscription spaces_subscription_;
  base::WeakPtrFactory<AiPageHandler> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_PAGE_HANDLER_H_
