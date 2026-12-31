// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_BUTTON_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_BUTTON_H_

#include <memory>

#include "base/callback_list.h"
#include "base/memory/raw_ref.h"
#include "base/scoped_observation.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/models/menu_model.h"
#include "ui/base/mojom/menu_source_type.mojom-forward.h"

class BrowserWindowInterface;

namespace munkin {

class AiColumn;

// The button of the toolbar that opens and closes the column with the AI. It's
// at the end where the column is, and only shows if there's some program that
// can answer. It's also where the agents ask the person what they need.
class AiButton : public ToolbarButton, public AiService::Observer {
  METADATA_HEADER(AiButton, ToolbarButton)

 public:
  AiButton(BrowserWindowInterface* browser,
           AiColumn* column,
           AiService* service);
  ~AiButton() override;

  // Adds one to `toolbar`, unless its window has no column.
  static void AddTo(views::View* toolbar, BrowserWindowInterface* browser);
  // Moves the one in `toolbar`, if it has one, to the side of the column.
  // `last` is the last view of the toolbar, without counting the menu.
  static void PlaceIn(views::View* toolbar, const views::View* last);

 private:
  // AiService::Observer:
  void OnAvailabilityChanged() override;

  // ToolbarButton:
  void PaintButtonContents(gfx::Canvas* canvas) override;
  bool ShouldShowMenu() override;
  void ShowDropDownMenu(ui::mojom::MenuSourceType source_type) override;

  void OnPressed();
  void OnOpenChanged();
  // Shows whether some agent waits for an answer.
  void OnQuestionsChanged();

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<AiColumn> column_;
  const raw_ref<AiService> service_;
  base::CallbackListSubscription open_subscription_;
  base::ScopedObservation<AiService, AiService::Observer> service_observation_{
      this};
  bool has_questions_ = false;
  base::CallbackListSubscription questions_subscription_;
  // What the person can do with the agents, once it has been shown.
  std::unique_ptr<ui::MenuModel> agents_menu_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_BUTTON_H_
