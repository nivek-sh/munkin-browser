// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/give_tab_menu.h"

#include <optional>
#include <utility>

#include "base/memory/weak_ptr.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/given_tab.h"
#include "chrome/browser/munkin/agents/given_tab_mark.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/agents/agents_presence.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/menus/simple_menu_model.h"

namespace munkin {

namespace {

// After the ones of the archive, because views look an item up by its command
// in the whole menu.
constexpr int kSee = 34900;
constexpr int kTakeBack = 34901;
constexpr int kAskInColumn = 34902;
constexpr int kFirstAgent = 34910;

AgentsService* GetService(tabs::TabInterface* tab) {
  return AgentsServiceFactory::GetForProfile(
      tab->GetBrowserWindowInterface()->GetProfile());
}

class GiveTabMenu : public ui::SimpleMenuModel,
                    public ui::SimpleMenuModel::Delegate {
 public:
  explicit GiveTabMenu(tabs::TabInterface* tab)
      : ui::SimpleMenuModel(this), tab_(tab->GetHandle()) {
    AgentsService* const service = GetService(tab);
    if (service->FindGivenPage(tab->GetContents()).page) {
      AddItemWithStringId(kSee, IDS_MUNKIN_AGENTS_WATCH_SEE);
      AddItemWithStringId(kTakeBack, IDS_MUNKIN_AGENTS_GIVE_BACK);
      return;
    }

    std::vector<std::u16string> reasons;
    for (const std::unique_ptr<Agent>& agent : service->agents()) {
      // The ones of the column get theirs with what they are asked for.
      if (!agent->is_connected() || agent->order() == Agent::Order::kStop ||
          service->settings().IsOwnProgram(agent->program())) {
        continue;
      }
      const std::u16string name = GetAgentName(*agent);
      if (const std::optional<NoTab> reason = agent->pages().CheckTab(tab)) {
        reasons.push_back(DescribeNoTab(*reason, name));
        continue;
      }
      AddItem(kFirstAgent + static_cast<int>(agents_.size()), name);
      SetMayHaveMnemonicsAt(GetItemCount() - 1, false);
      agents_.push_back(agent->GetWeakPtr());
    }
    if (agents_.empty() && reasons.empty()) {
      AddTitle(l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_GIVE_NOBODY));
    }
    if (AiColumn* const column =
            AiColumn::From(tab->GetBrowserWindowInterface());
        column && column->CanOpen()) {
      AddItemWithStringId(kAskInColumn, IDS_MUNKIN_AGENTS_GIVE_COLUMN);
    }
    if (!reasons.empty()) {
      AddSeparator(ui::NORMAL_SEPARATOR);
      for (const std::u16string& reason : reasons) {
        AddTitle(reason);
      }
    }
  }

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override {
    tabs::TabInterface* const tab = tab_.Get();
    if (!tab) {
      return;
    }
    if (command_id == kSee || command_id == kTakeBack) {
      const AgentsService::GivenPage given =
          GetService(tab)->FindGivenPage(tab->GetContents());
      if (!given.page) {
        return;
      }
      if (command_id == kSee) {
        AgentsPresenceFactory::GetForProfile(
            tab->GetBrowserWindowInterface()->GetProfile())
            ->ShowPage(*given.agent, given.page->id());
      } else {
        given.agent->pages().ReturnTab(*given.page, MakeTakenBackError());
      }
      return;
    }
    if (command_id == kAskInColumn) {
      if (AiColumn* const column =
              AiColumn::From(tab->GetBrowserWindowInterface())) {
        column->OfferTab(tab_);
      }
      return;
    }
    Agent* const agent = agents_[command_id - kFirstAgent].get();
    // Something may have changed while the menu was open.
    if (agent && agent->is_connected() &&
        agent->order() != Agent::Order::kStop &&
        !agent->pages().CheckTab(tab)) {
      agent->TakeTab(tab);
    }
  }

 private:
  const tabs::TabHandle tab_;
  std::vector<base::WeakPtr<Agent>> agents_;
};

}  // namespace

std::unique_ptr<ui::SimpleMenuModel> CreateGiveTabMenu(
    const std::vector<tabs::TabHandle>& tabs) {
  tabs::TabInterface* const tab =
      tabs.size() == 1 ? tabs.front().Get() : nullptr;
  AgentsService* const service = tab ? GetService(tab) : nullptr;
  if (!service || !service->settings().is_on() ||
      (!GivenTab::CanTake(tab) &&
       !service->FindGivenPage(tab->GetContents()).page)) {
    return nullptr;
  }
  return std::make_unique<GiveTabMenu>(tab);
}

std::u16string GetGiveTabMenuLabel(const std::vector<tabs::TabHandle>& tabs) {
  const std::u16string holder =
      GetGivenTabHolder(tabs.front().Get()->GetContents());
  return holder.empty() ? l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_GIVE_MENU)
                        : l10n_util::GetStringFUTF16(
                              IDS_MUNKIN_AGENTS_GIVE_HOLDER, holder);
}

}  // namespace munkin
