// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/agents_menu.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/ui/munkin/agents/agents_presence.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/menus/simple_menu_model.h"

namespace munkin {

namespace {

// Nothing uses the ids of the submenus, but they have to be apart from the
// commands.
constexpr int kFirstSubmenu = 10000;

// `&` would mark the letter after it.
std::u16string EscapeText(const std::u16string& text) {
  std::u16string escaped;
  base::ReplaceChars(text, u"&", u"&&", &escaped);
  return escaped;
}

}  // namespace

AgentsMenu::AgentsMenu(AgentsPresence* presence, base::RepeatingClosure closed)
    : StatusIconMenuModel(this),
      presence_(presence),
      closed_(std::move(closed)) {
  const std::vector<Agent*> agents = presence->GetAgents();
  for (Agent* const agent : agents) {
    if (agent->questions().pending()) {
      Add(*this,
          l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_ASKS,
                                     EscapeText(GetAgentName(*agent))),
          base::BindRepeating(&AgentsPresence::ShowQuestion,
                              base::Unretained(presence),
                              agent->questions().pending()->id));
    }
  }
  if (GetItemCount()) {
    AddSeparator(ui::NORMAL_SEPARATOR);
  }
  bool can_stop = false;
  for (Agent* const agent : agents) {
    can_stop |= agent->is_connected() && agent->order() != Agent::Order::kStop;
    const std::u16string text = l10n_util::GetStringFUTF16(
        IDS_MUNKIN_AGENTS_WATCH_MENU_AGENT, EscapeText(GetAgentName(*agent)),
        EscapeText(DescribeNow(*agent)));
    if (agents.size() == 1) {
      AddTitle(text);
      AddActionsOf(*this, *agent);
    } else {
      submenus_.push_back(std::make_unique<ui::SimpleMenuModel>(this));
      AddActionsOf(*submenus_.back(), *agent);
      AddSubMenu(kFirstSubmenu + static_cast<int>(submenus_.size()), text,
                 submenus_.back().get());
    }
  }
  if (GetItemCount()) {
    AddSeparator(ui::NORMAL_SEPARATOR);
  }
  if (agents.size() > 1) {
    AddText(*this, IDS_MUNKIN_AGENTS_WATCH_SEE_ALL,
            base::BindRepeating(&AgentsPresence::ShowAll,
                                base::Unretained(presence)));
    if (can_stop) {
      AddText(*this, IDS_MUNKIN_AGENTS_WATCH_STOP_ALL,
              base::BindRepeating(&AgentsPresence::StopAll,
                                  base::Unretained(presence)));
    }
  }
  AddText(*this, IDS_MUNKIN_AGENTS_WATCH_HISTORY,
          base::BindRepeating(&AgentsPresence::ShowHistory,
                              base::Unretained(presence)));
  AddText(*this, IDS_MUNKIN_AGENTS_WATCH_SETTINGS,
          base::BindRepeating(&AgentsPresence::ShowSettings,
                              base::Unretained(presence)));
}

AgentsMenu::~AgentsMenu() = default;

void AgentsMenu::AddActionsOf(ui::SimpleMenuModel& menu, Agent& agent) {
  const auto call = [&](void (*run)(AgentsPresence*, Agent&)) {
    return base::BindRepeating(
        [](void (*run)(AgentsPresence*, Agent&), AgentsPresence* presence,
           base::WeakPtr<Agent> agent) {
          if (agent) {
            run(presence, *agent);
          }
        },
        run, base::Unretained(presence_.get()), agent.GetWeakPtr());
  };
  AddText(menu, IDS_MUNKIN_AGENTS_WATCH_SEE,
          call([](AgentsPresence* presence, Agent& agent) {
            presence->ShowAgent(agent);
          }));
  if (!agent.is_connected()) {
    return;
  }
  if (agent.order() == Agent::Order::kStop) {
    AddText(menu, IDS_MUNKIN_AGENTS_WATCH_AGAIN,
            call([](AgentsPresence* presence, Agent& agent) { agent.Work(); }));
    return;
  }
  if (agent.is_paused()) {
    AddText(menu, IDS_MUNKIN_AGENTS_WATCH_RESUME,
            call([](AgentsPresence* presence, Agent& agent) { agent.Work(); }));
  } else {
    AddText(menu, IDS_MUNKIN_AGENTS_WATCH_PAUSE,
            call([](AgentsPresence* presence, Agent& agent) { agent.Wait(); }));
  }
  AddText(menu, IDS_MUNKIN_AGENTS_WATCH_STOP,
          call([](AgentsPresence* presence, Agent& agent) { agent.Stop(); }));
}

void AgentsMenu::Add(ui::SimpleMenuModel& menu,
                     const std::u16string& text,
                     base::RepeatingClosure run) {
  actions_.push_back(std::move(run));
  menu.AddItem(static_cast<int>(actions_.size()), text);
}

void AgentsMenu::AddText(ui::SimpleMenuModel& menu,
                         int text,
                         base::RepeatingClosure run) {
  Add(menu, l10n_util::GetStringUTF16(text), std::move(run));
}

void AgentsMenu::ExecuteCommand(int command, int event_flags) {
  if (command > 0 && command <= static_cast<int>(actions_.size())) {
    // Later, because it can change the menu.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, actions_[command - 1]);
  }
}

void AgentsMenu::OnMenuWillShow(ui::SimpleMenuModel* source) {
  if (source == this) {
    is_showing_ = true;
  }
}

void AgentsMenu::MenuClosed(ui::SimpleMenuModel* source) {
  if (source == this) {
    is_showing_ = false;
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                             closed_);
  }
}

}  // namespace munkin
