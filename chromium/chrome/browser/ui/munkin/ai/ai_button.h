// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_BUTTON_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_BUTTON_H_

#include "base/callback_list.h"
#include "base/memory/raw_ref.h"
#include "base/scoped_observation.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "ui/base/metadata/metadata_header_macros.h"

class BrowserWindowInterface;

namespace munkin {

class AiColumn;

// The button of the toolbar that opens and closes the column with the AI. It's
// at the end where the column is, and only shows if there's some program that
// can answer.
class AiButton : public ToolbarButton, public AiService::Observer {
  METADATA_HEADER(AiButton, ToolbarButton)

 public:
  AiButton(AiColumn* column, AiService* service);
  ~AiButton() override;

  // Adds one to `toolbar`, unless its window has no column.
  static void AddTo(views::View* toolbar, BrowserWindowInterface* browser);
  // Moves the one in `toolbar`, if it has one, to the side of the column.
  // `last` is the last view of the toolbar, without counting the menu.
  static void PlaceIn(views::View* toolbar, const views::View* last);

 private:
  // AiService::Observer:
  void OnAvailabilityChanged() override;

  void OnPressed();
  void OnOpenChanged();

  const raw_ref<AiColumn> column_;
  const raw_ref<AiService> service_;
  base::CallbackListSubscription open_subscription_;
  base::ScopedObservation<AiService, AiService::Observer> service_observation_{
      this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_BUTTON_H_
