// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENT_WINDOW_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENT_WINDOW_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_observer.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_delegate.h"

namespace views {
class BoxLayoutView;
class Label;
class LabelButton;
class MdTextButton;
class ToggleImageButton;
class View;
class WebView;
}  // namespace views

namespace munkin {

class Agent;
class AgentPage;
class AgentsService;
class PageMirror;
class StepsView;

// Shows what the agents do, one of them or all at once. It only looks: the
// pages don't notice. The person can also take the control of a page, and then
// it's here for real until they give it back.
class AgentWindow : public views::WidgetDelegate, public ThemeServiceObserver {
 public:
  class Delegate {
   public:
    // Has to destroy the window.
    virtual void OnWindowClosed() = 0;
    // The person wants to see the question of `agent`, next to `anchor`.
    virtual void ShowQuestionOf(Agent& agent, views::View* anchor) = 0;

   protected:
    virtual ~Delegate() = default;
  };

  // It starts at `bounds`, or in the middle if it's empty.
  AgentWindow(AgentsService* service,
              Delegate* delegate,
              const gfx::Rect& bounds);
  AgentWindow(const AgentWindow&) = delete;
  AgentWindow& operator=(const AgentWindow&) = delete;
  ~AgentWindow() override;

  // Shows `agent`, or all of them if it's null, and brings the window to the
  // front.
  void Show(Agent* agent);
  // Shows `agent` with the page with the id `page`.
  void ShowPageOf(Agent& agent, const std::string& page);
  // Shows `agent` with the page with the id `page` in the hands of the person.
  void ShowInControl(Agent& agent, const std::string& page);

  gfx::Rect GetBounds() const;

 private:
  // ThemeServiceObserver:
  void OnThemeChanged() override;

  class Middle;
  class Cell;
  class PageButton;

  void SetAgent(Agent* agent);
  // For the views that wouldn't be there anymore after it.
  void SetAgentLater(base::WeakPtr<Agent> agent);
  void OnClosed(views::Widget::ClosedReason reason);

  // Shows what there is now.
  void Update();
  void UpdateGrid();
  void UpdateAgent();
  void UpdateHeader(Agent& agent, AgentPage* page);
  void UpdatePageButtons(Agent& agent, AgentPage* page);
  void UpdateBar(Agent& agent, AgentPage* page);
  void UpdateSteps(Agent& agent, AgentPage* page);
  // Shows the page itself, a copy of it, or nothing.
  void ShowPage(AgentPage* page);

  // Returns the one to show, or null.
  AgentPage* GetPage(Agent& agent) const;

  void ToggleOnTop();
  void ToggleSteps();
  void ToggleDock();
  void ChoosePage(const std::string& page);
  void ChooseStep(int step);
  void ToggleControl();
  void TakeControl(AgentPage& page);
  void GiveBack();
  void Keep();
  void TogglePause();
  void ToggleStop();
  void Answer();

  const raw_ref<AgentsService> service_;
  const raw_ref<Delegate> delegate_;

  // Null if it shows all of them.
  base::WeakPtr<Agent> agent_;
  bool shows_all_ = false;
  // Its page that the person has chosen, or empty to follow the agent.
  std::string chosen_page_;
  // The last step that has been marked in the page.
  int marked_step_ = 0;
  // The agents know that they are watched until these are gone.
  std::vector<base::ScopedClosureRunner> watches_;

  bool shows_steps_ = false;
  bool is_docked_ = false;
  bool is_on_top_ = false;

  raw_ptr<views::View> root_;
  raw_ptr<views::View> back_button_;
  raw_ptr<views::Label> space_dot_;
  raw_ptr<views::Label> name_;
  raw_ptr<views::Label> place_;
  raw_ptr<views::Label> control_label_;
  raw_ptr<views::ToggleImageButton> on_top_button_;
  raw_ptr<views::BoxLayoutView> page_buttons_;
  raw_ptr<Middle> middle_;
  raw_ptr<PageMirror> mirror_;
  raw_ptr<views::WebView> web_view_;
  raw_ptr<views::Label> no_pages_;
  raw_ptr<StepsView> steps_;
  raw_ptr<views::View> grid_;
  raw_ptr<views::BoxLayoutView> bar_;
  raw_ptr<views::LabelButton> now_;
  raw_ptr<views::MdTextButton> answer_button_;
  raw_ptr<views::MdTextButton> control_button_;
  raw_ptr<views::MdTextButton> keep_button_;
  raw_ptr<views::MdTextButton> pause_button_;
  raw_ptr<views::MdTextButton> stop_button_;

  base::CallbackListSubscription activity_subscription_;
  // For the pages that go somewhere else while the person uses them.
  base::CallbackListSubscription let_go_subscription_;
  std::unique_ptr<views::Widget> widget_;
  base::ScopedObservation<ThemeService, ThemeServiceObserver>
      theme_observation_{this};
  base::WeakPtrFactory<AgentWindow> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENT_WINDOW_H_
