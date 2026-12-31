// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_MENU_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_MENU_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "chrome/browser/status_icons/status_icon_menu_model.h"

namespace munkin {

class Agent;
class AgentsPresence;

// What the person can do with the agents, from the icon by the clock and from
// the button of the AI. It's of one moment, so it has to be made again when
// something changes.
class AgentsMenu : public StatusIconMenuModel,
                   public StatusIconMenuModel::Delegate {
 public:
  // `presence` has to live longer. `closed` runs each time after it has been
  // shown, and it can destroy it.
  AgentsMenu(AgentsPresence* presence, base::RepeatingClosure closed);
  AgentsMenu(const AgentsMenu&) = delete;
  AgentsMenu& operator=(const AgentsMenu&) = delete;
  ~AgentsMenu() override;

  bool is_showing() const { return is_showing_; }

  // StatusIconMenuModel::Delegate:
  void ExecuteCommand(int command, int event_flags) override;

  // StatusIconMenuModel:
  void OnMenuWillShow(ui::SimpleMenuModel* source) override;
  void MenuClosed(ui::SimpleMenuModel* source) override;

 private:
  void Add(ui::SimpleMenuModel& menu,
           const std::u16string& text,
           base::RepeatingClosure run);
  void AddText(ui::SimpleMenuModel& menu, int text, base::RepeatingClosure run);
  void AddActionsOf(ui::SimpleMenuModel& menu, Agent& agent);

  const raw_ptr<AgentsPresence> presence_;
  const base::RepeatingClosure closed_;
  bool is_showing_ = false;
  // By their command, from 1.
  std::vector<base::RepeatingClosure> actions_;
  std::vector<std::unique_ptr<ui::SimpleMenuModel>> submenus_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_MENU_H_
