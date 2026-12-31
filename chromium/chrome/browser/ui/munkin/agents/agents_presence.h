// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_PRESENCE_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_PRESENCE_H_

#include <memory>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/timer/timer.h"
#include "base/win/registry.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "chrome/browser/status_icons/status_icon_observer.h"
#include "chrome/browser/ui/munkin/agents/agent_window.h"
#include "chrome/browser/ui/munkin/agents/stop_shortcut.h"
#include "components/keyed_service/core/keyed_service.h"
#include "ui/gfx/geometry/rect.h"

class BrowserWindowInterface;
class Profile;
class ScopedKeepAlive;
class ScopedProfileKeepAlive;
class StatusIcon;

namespace munkin {

class Agent;
class AgentsMenu;
class AgentsService;

// What the person sees of the agents of a profile outside of its windows: the
// icon by the clock, the notices and the window that shows what they do. It
// never comes to the front unless the person asks for it.
class AgentsPresence : public KeyedService,
                       public AgentWindow::Delegate,
                       public StopShortcut::Delegate,
                       public StatusIconObserver {
 public:
  AgentsPresence(Profile* profile, AgentsService* service);
  AgentsPresence(const AgentsPresence&) = delete;
  AgentsPresence& operator=(const AgentsPresence&) = delete;
  ~AgentsPresence() override;

  enum class ExitAnswer {
    // The window doesn't close.
    kStay,
    // The agents go on without it.
    kKeep,
    kStop,
  };

  // The ones that have done something.
  std::vector<Agent*> GetAgents() const;

  void ShowAgent(Agent& agent);
  void ShowAll();
  // Shows the page with the id `page` of `agent`.
  void ShowPage(Agent& agent, const std::string& page);
  // The same, for the person to use it.
  void TakeControl(Agent& agent, const std::string& page);
  // Shows the question with the id `id`, or the first one if it's gone.
  void ShowQuestion(int id);
  void ShowSettings();
  void ShowHistory();

  // `browser` is about to close. If it's the last one of the profile, and
  // there are agents working, the person decides what happens to them. Returns
  // whether it can close already. If it can't, `callback` runs later with
  // whether it can.
  bool CanClose(BrowserWindowInterface* browser,
                base::OnceCallback<void(bool can_close)> callback);

  // AgentWindow::Delegate:
  void OnWindowClosed() override;
  void ShowQuestionOf(Agent& agent, views::View* anchor) override;

  // StopShortcut::Delegate:
  void StopAll() override;
  void TellStopped() override;
  void TellTaken() override;

  // StatusIconObserver:
  void OnStatusIconClicked() override;
  void OnBalloonClicked() override;

  // KeyedService:
  void Shutdown() override;

 private:
  AgentWindow& GetWindow();

  // Shows what there is now.
  void Update();
  void UpdateIcon();
  void UpdateMenu();
  void RemoveIcon();
  // Tells about a question that nobody has been told about.
  void UpdateNotice();
  void WatchTaskbar();

  int CountWorking() const;
  // Goes on without windows until the agents finish.
  void KeepAlive();
  void StopKeepingAliveIfDone();
  void OnExitAnswered(base::OnceCallback<void(bool)> callback,
                      ExitAnswer answer,
                      bool remembers);

  const raw_ref<Profile> profile_;
  // Null after Shutdown().
  raw_ptr<AgentsService> service_;

  std::unique_ptr<AgentWindow> window_;
  gfx::Rect window_bounds_;

  raw_ptr<StatusIcon> icon_ = nullptr;
  // It's of the icon.
  raw_ptr<AgentsMenu> menu_ = nullptr;
  bool is_observing_icon_ = false;
  bool has_dot_ = false;
  std::u16string tooltip_;
  base::win::RegKey taskbar_colors_;
  bool is_taskbar_dark_ = false;
  // The id of the last question that it has told about.
  int noticed_question_ = 0;

  // Whether it's asking what happens to the agents when the window closes.
  bool is_asking_ = false;
  std::unique_ptr<ScopedKeepAlive> keep_alive_;
  std::unique_ptr<ScopedProfileKeepAlive> profile_keep_alive_;
  base::RepeatingTimer keep_alive_timer_;

  base::CallbackListSubscription activity_subscription_;
  base::CallbackListSubscription terminating_subscription_;
  base::WeakPtrFactory<AgentsPresence> weak_factory_{this};
};

class AgentsPresenceFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns null when there's no AgentsService.
  static AgentsPresence* GetForProfile(Profile* profile);
  static AgentsPresenceFactory* GetInstance();

 private:
  friend class base::NoDestructor<AgentsPresenceFactory>;
  AgentsPresenceFactory();
  ~AgentsPresenceFactory() override;

  // ProfileKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  bool ServiceIsCreatedWithBrowserContext() const override;
  bool ServiceIsNULLWhileTesting() const override;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_PRESENCE_H_
