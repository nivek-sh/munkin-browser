// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/agents_presence.h"

#include <windows.h>

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/i18n/number_formatting.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/lifetime/browser_shutdown.h"
#include "chrome/browser/lifetime/termination_notification.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/question_text.h"
#include "chrome/browser/profiles/keep_alive/profile_keep_alive_types.h"
#include "chrome/browser/profiles/keep_alive/scoped_profile_keep_alive.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/status_icons/status_icon.h"
#include "chrome/browser/status_icons/status_tray.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/desktop_browser_window_capabilities.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/munkin/agents/agents_exit.h"
#include "chrome/browser/ui/munkin/agents/agents_menu.h"
#include "chrome/browser/ui/munkin/agents/question_bubble.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/grit/generated_resources.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/keep_alive_registry/keep_alive_types.h"
#include "components/keep_alive_registry/scoped_keep_alive.h"
#include "ui/base/base_window.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/models/dialog_model_host.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/message_center/public/cpp/notifier_id.h"

namespace munkin {

namespace {

DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kRememberCheckbox);

constexpr SkColor kDotColor = SkColorSetRGB(0xFF, 0x9F, 0x2E);

constexpr base::TimeDelta kTimeToCheck = base::Seconds(15);

// What Windows shows of a notice.
constexpr size_t kMaxNoticeSize = 250;

// What the person says when they close the last window.
class ExitDialog : public ui::DialogModelDelegate {
 public:
  using AnswerCallback =
      base::OnceCallback<void(AgentsPresence::ExitAnswer, bool remembers)>;

  explicit ExitDialog(AnswerCallback callback)
      : callback_(std::move(callback)) {}

  void Answer(AgentsPresence::ExitAnswer answer) {
    if (callback_) {
      std::move(callback_).Run(answer,
                               dialog_model()
                                   ->GetCheckboxByUniqueId(kRememberCheckbox)
                                   ->is_checked());
    }
  }
  void StopAndClose(const ui::Event& event) {
    Answer(AgentsPresence::ExitAnswer::kStop);
    dialog_model()->host()->Close();
  }
  // It has closed without an answer.
  void OnDestroying() {
    if (callback_) {
      std::move(callback_).Run(AgentsPresence::ExitAnswer::kStay, false);
    }
  }

 private:
  AnswerCallback callback_;
};

// The logo, for a taskbar that is dark or not.
gfx::ImageSkia CreateIcon(bool is_dark, bool has_dot) {
  const int size = std::max(GetSystemMetrics(SM_CXSMICON), 16);
  gfx::Canvas canvas(gfx::Size(size, size), /*image_scale=*/1,
                     /*is_opaque=*/false);
  canvas.DrawImageInt(
      gfx::CreateVectorIcon(kBrowserLogoOldIcon, size,
                            is_dark ? SK_ColorWHITE : SK_ColorBLACK),
      0, 0);
  if (has_dot) {
    const float radius = size * 0.25f;
    const gfx::PointF center(size - radius, radius);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    // Apart from the logo.
    flags.setBlendMode(SkBlendMode::kClear);
    canvas.DrawCircle(center, radius * 1.4f, flags);
    flags.setBlendMode(SkBlendMode::kSrcOver);
    flags.setColor(kDotColor);
    canvas.DrawCircle(center, radius, flags);
  }
  return gfx::ImageSkia::CreateFrom1xBitmap(canvas.GetBitmap());
}

}  // namespace

AgentsPresence::AgentsPresence(Profile* profile, AgentsService* service)
    : profile_(*profile), service_(service) {
  activity_subscription_ = service->RegisterActivity(
      base::BindRepeating(&AgentsPresence::Update, base::Unretained(this)));
  terminating_subscription_ = browser_shutdown::AddAppTerminatingCallback(
      base::BindOnce(&AgentsPresence::Shutdown, base::Unretained(this)));
}

AgentsPresence::~AgentsPresence() = default;

void AgentsPresence::Shutdown() {
  weak_factory_.InvalidateWeakPtrs();
  activity_subscription_ = {};
  terminating_subscription_ = {};
  keep_alive_timer_.Stop();
  StopShortcut::Get().SetCanStop(this, false);
  window_.reset();
  RemoveIcon();
  service_ = nullptr;
  profile_keep_alive_.reset();
  keep_alive_.reset();
}

std::vector<Agent*> AgentsPresence::GetAgents() const {
  std::vector<Agent*> agents;
  if (service_) {
    for (const std::unique_ptr<Agent>& agent : service_->agents()) {
      if (agent->HasStarted()) {
        agents.push_back(agent.get());
      }
    }
  }
  return agents;
}

AgentWindow& AgentsPresence::GetWindow() {
  if (!window_) {
    window_ = std::make_unique<AgentWindow>(service_, this, window_bounds_);
  }
  return *window_;
}

void AgentsPresence::ShowAgent(Agent& agent) {
  GetWindow().Show(&agent);
}

void AgentsPresence::ShowAll() {
  if (service_) {
    GetWindow().Show(nullptr);
  }
}

void AgentsPresence::ShowPage(Agent& agent, const std::string& page) {
  GetWindow().ShowPageOf(agent, page);
}

void AgentsPresence::TakeControl(Agent& agent, const std::string& page) {
  GetWindow().ShowInControl(agent, page);
}

void AgentsPresence::ShowQuestion(int id) {
  if (service_ && !service_->GetQuestions().empty()) {
    ShowQuestionBubble(nullptr, service_, id);
  }
}

void AgentsPresence::ShowSettings() {
  chrome::ShowSettingsSubPageForProfile(&*profile_, "agents");
}

void AgentsPresence::ShowHistory() {
  chrome::ShowSettingsSubPageForProfile(&*profile_, "agents/history");
}

void AgentsPresence::StopAll() {
  for (Agent* const agent : GetAgents()) {
    if (agent->is_connected()) {
      agent->Stop();
    }
  }
  StopKeepingAliveIfDone();
}

void AgentsPresence::OnWindowClosed() {
  window_bounds_ = window_->GetBounds();
  window_.reset();
}

void AgentsPresence::ShowQuestionOf(Agent& agent, views::View* anchor) {
  if (const AgentQuestion* const question = agent.questions().pending()) {
    ShowQuestionBubble(anchor, service_, question->id);
  }
}

void AgentsPresence::OnStatusIconClicked() {
  ShowQuestion(0);
}

void AgentsPresence::OnBalloonClicked() {
  ShowQuestion(noticed_question_);
}

void AgentsPresence::Update() {
  if (GetAgents().empty()) {
    RemoveIcon();
  } else {
    UpdateIcon();
    UpdateMenu();
    UpdateNotice();
  }
  StopShortcut::Get().SetCanStop(
      this, std::ranges::any_of(GetAgents(), [](Agent* agent) {
        return agent->is_connected() && agent->order() != Agent::Order::kStop;
      }));
  StopKeepingAliveIfDone();
}

void AgentsPresence::UpdateIcon() {
  const std::vector<AgentsService::Question> questions =
      service_->GetQuestions();
  const bool has_dot = !questions.empty();
  std::u16string tooltip;
  if (has_dot) {
    tooltip = l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_TRAY_ASKS,
                                         GetAgentName(*questions[0].agent));
  } else if (const int working = CountWorking(); working > 1) {
    tooltip = l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_TRAY_MANY,
                                         base::FormatNumber(working));
  } else {
    tooltip =
        l10n_util::GetStringUTF16(working ? IDS_MUNKIN_AGENTS_WATCH_TRAY_ONE
                                          : IDS_MUNKIN_AGENTS_WATCH_TRAY_NONE);
  }

  if (!icon_) {
    StatusTray* const tray = g_browser_process->status_tray();
    if (!tray) {
      return;
    }
    WatchTaskbar();
    icon_ = tray->CreateStatusIcon(
        StatusTray::OTHER_ICON, CreateIcon(is_taskbar_dark_, has_dot), tooltip);
    if (!icon_) {
      return;
    }
  } else {
    if (has_dot_ != has_dot) {
      icon_->SetImage(CreateIcon(is_taskbar_dark_, has_dot));
    }
    if (tooltip_ != tooltip) {
      icon_->SetToolTip(tooltip);
    }
  }
  has_dot_ = has_dot;
  tooltip_ = tooltip;
  // Without it, a click opens the menu.
  if (is_observing_icon_ != has_dot) {
    is_observing_icon_ = has_dot;
    if (has_dot) {
      icon_->AddObserver(this);
    } else {
      icon_->RemoveObserver(this);
    }
  }
}

void AgentsPresence::UpdateMenu() {
  if (!icon_ || (menu_ && menu_->is_showing())) {
    return;
  }
  auto menu = std::make_unique<AgentsMenu>(
      this,
      base::BindRepeating(&AgentsPresence::Update, weak_factory_.GetWeakPtr()));
  menu_ = menu.get();
  icon_->SetContextMenu(std::move(menu));
}

void AgentsPresence::RemoveIcon() {
  if (!icon_) {
    return;
  }
  if (is_observing_icon_) {
    icon_->RemoveObserver(this);
    is_observing_icon_ = false;
  }
  menu_ = nullptr;
  if (StatusTray* const tray = g_browser_process->status_tray()) {
    tray->RemoveStatusIcon(std::exchange(icon_, nullptr));
  }
  icon_ = nullptr;
  // Closing it doesn't stop watching it.
  taskbar_colors_ = base::win::RegKey();
}

void AgentsPresence::WatchTaskbar() {
  if (!taskbar_colors_.Valid() &&
      taskbar_colors_.Open(HKEY_CURRENT_USER,
                           L"Software\\Microsoft\\Windows\\CurrentVersion\\"
                           L"Themes\\Personalize",
                           KEY_READ | KEY_NOTIFY) != ERROR_SUCCESS) {
    return;
  }
  DWORD is_light = 1;
  taskbar_colors_.ReadValueDW(L"SystemUsesLightTheme", &is_light);
  is_taskbar_dark_ = !is_light;
  if (icon_) {
    icon_->SetImage(CreateIcon(is_taskbar_dark_, has_dot_));
  }
  // It only tells once.
  taskbar_colors_.StartWatching(
      base::BindOnce(&AgentsPresence::WatchTaskbar, base::Unretained(this)));
}

void AgentsPresence::UpdateNotice() {
  const std::vector<AgentsService::Question> questions =
      service_->GetQuestions();
  const auto question = std::ranges::find_if(questions, [&](const auto& each) {
    // The program already tells about the ones that are inside of it.
    return each.question->id > noticed_question_ &&
           !each.agent->questions().is_in_program();
  });
  if (!icon_ || question == questions.end()) {
    return;
  }
  noticed_question_ = question->question->id;
  const QuestionText text = DescribeQuestion(&*profile_, *question->question);
  std::u16string sentence =
      l10n_util::GetStringFUTF16(text.sentence, text.parts, nullptr);
  if (sentence.size() > kMaxNoticeSize) {
    sentence = sentence.substr(0, kMaxNoticeSize) + u"\u2026";
  }
  icon_->DisplayBalloon(
      gfx::ImageSkia(),
      l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_ASKS,
                                 GetAgentName(*question->agent)),
      sentence, message_center::NotifierId());
}

void AgentsPresence::TellStopped() {
  if (icon_) {
    // There may be nothing else in view that says it.
    icon_->DisplayBalloon(
        gfx::ImageSkia(),
        l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_ALL_STOPPED),
        l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_ALL_STOPPED_BODY),
        message_center::NotifierId());
  }
}

void AgentsPresence::TellTaken() {
  if (icon_) {
    icon_->DisplayBalloon(
        gfx::ImageSkia(),
        l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_SHORTCUT_TAKEN),
        l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_SHORTCUT_TAKEN_BODY),
        message_center::NotifierId());
  }
}

int AgentsPresence::CountWorking() const {
  return std::ranges::count_if(GetAgents(), &Agent::IsWorking);
}

bool AgentsPresence::CanClose(BrowserWindowInterface* browser,
                              base::OnceCallback<void(bool)> callback) {
  const int working = CountWorking();
  if (!working || keep_alive_ || browser_shutdown::IsTryingToQuit() ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return true;
  }
  bool is_last = true;
  ProfileBrowserCollection::GetForProfile(&*profile_)
      ->ForEach([&](BrowserWindowInterface* other) {
        is_last = other == browser ||
                  other->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
                  other->capabilities()->IsAttemptingToCloseBrowser();
        return is_last;
      });
  if (!is_last) {
    return true;
  }
  switch (service_->settings().last_window()) {
    case AgentSettings::LastWindow::kKeep:
      KeepAlive();
      return true;
    case AgentSettings::LastWindow::kStop:
      StopAll();
      return true;
    case AgentSettings::LastWindow::kAsk:
      break;
  }

  if (is_asking_) {
    return false;
  }
  is_asking_ = true;
  auto delegate = std::make_unique<ExitDialog>(
      base::BindOnce(&AgentsPresence::OnExitAnswered,
                     weak_factory_.GetWeakPtr(), std::move(callback)));
  ExitDialog* const dialog = delegate.get();
  constrained_window::ShowBrowserModal(
      ui::DialogModel::Builder(std::move(delegate))
          .SetInternalName("MunkinAgentsExit")
          .SetTitle(working > 1 ? l10n_util::GetStringFUTF16(
                                      IDS_MUNKIN_AGENTS_WATCH_EXIT_MANY,
                                      base::FormatNumber(working))
                                : l10n_util::GetStringUTF16(
                                      IDS_MUNKIN_AGENTS_WATCH_EXIT_ONE))
          .AddParagraph(ui::DialogModelLabel(IDS_MUNKIN_AGENTS_WATCH_EXIT_BODY))
          .AddCheckbox(
              kRememberCheckbox,
              ui::DialogModelLabel(IDS_MUNKIN_AGENTS_WATCH_EXIT_REMEMBER))
          .AddOkButton(
              base::BindOnce(&ExitDialog::Answer, base::Unretained(dialog),
                             ExitAnswer::kKeep),
              ui::DialogModel::Button::Params().SetLabel(
                  l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_EXIT_KEEP)))
          .AddCancelButton(base::DoNothing())
          .AddExtraButton(
              base::BindRepeating(&ExitDialog::StopAndClose,
                                  base::Unretained(dialog)),
              ui::DialogModel::Button::Params().SetLabel(
                  l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_EXIT_STOP)))
          .SetDialogDestroyingCallback(base::BindOnce(&ExitDialog::OnDestroying,
                                                      base::Unretained(dialog)))
          .Build(),
      browser->GetWindow()->GetNativeWindow());
  return false;
}

void AgentsPresence::OnExitAnswered(base::OnceCallback<void(bool)> callback,
                                    ExitAnswer answer,
                                    bool remembers) {
  is_asking_ = false;
  if (answer == ExitAnswer::kStay) {
    std::move(callback).Run(false);
    return;
  }
  const bool keeps = answer == ExitAnswer::kKeep;
  if (remembers) {
    service_->settings().SetLastWindow(keeps
                                           ? AgentSettings::LastWindow::kKeep
                                           : AgentSettings::LastWindow::kStop);
  }
  if (keeps) {
    KeepAlive();
  } else {
    StopAll();
  }
  std::move(callback).Run(true);
}

void AgentsPresence::KeepAlive() {
  if (keep_alive_) {
    return;
  }
  keep_alive_ = std::make_unique<ScopedKeepAlive>(
      KeepAliveOrigin::BACKGROUND_MODE_MANAGER,
      KeepAliveRestartOption::DISABLED);
  profile_keep_alive_ = std::make_unique<ScopedProfileKeepAlive>(
      &*profile_, ProfileKeepAliveOrigin::kBackgroundMode);
  // Nothing tells when an agent has rested enough.
  keep_alive_timer_.Start(
      FROM_HERE, kTimeToCheck,
      base::BindRepeating(&AgentsPresence::StopKeepingAliveIfDone,
                          base::Unretained(this)));
}

void AgentsPresence::StopKeepingAliveIfDone() {
  // Someone may be reading what they have done.
  if (!keep_alive_ || CountWorking() || window_) {
    return;
  }
  keep_alive_timer_.Stop();
  // Later, because it can destroy this.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce([](std::unique_ptr<ScopedKeepAlive> keep_alive,
                        std::unique_ptr<ScopedProfileKeepAlive> of_profile) {},
                     std::move(keep_alive_), std::move(profile_keep_alive_)));
}

bool CanCloseWithAgents(BrowserWindowInterface* browser,
                        base::OnceCallback<void(bool can_close)> callback) {
  AgentsPresence* const presence =
      AgentsPresenceFactory::GetForProfile(browser->GetProfile());
  return !presence || presence->CanClose(browser, std::move(callback));
}

// static
AgentsPresence* AgentsPresenceFactory::GetForProfile(Profile* profile) {
  return static_cast<AgentsPresence*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
AgentsPresenceFactory* AgentsPresenceFactory::GetInstance() {
  static base::NoDestructor<AgentsPresenceFactory> instance;
  return instance.get();
}

AgentsPresenceFactory::AgentsPresenceFactory()
    : ProfileKeyedServiceFactory("MunkinAgentsPresence",
                                 ProfileSelections::BuildForRegularProfile()) {
  DependsOn(AgentsServiceFactory::GetInstance());
  DependsOn(SpacesServiceFactory::GetInstance());
}

AgentsPresenceFactory::~AgentsPresenceFactory() = default;

std::unique_ptr<KeyedService>
AgentsPresenceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  Profile* const profile = Profile::FromBrowserContext(context);
  AgentsService* const service = AgentsServiceFactory::GetForProfile(profile);
  return service ? std::make_unique<AgentsPresence>(profile, service) : nullptr;
}

bool AgentsPresenceFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

bool AgentsPresenceFactory::ServiceIsNULLWhileTesting() const {
  return true;
}

}  // namespace munkin
