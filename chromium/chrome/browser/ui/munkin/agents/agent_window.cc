// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/agent_window.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/file_select_helper.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_pages.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_steps.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/agents/page_mirror.h"
#include "chrome/browser/ui/munkin/agents/space_tabs.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/browser/ui/munkin/agents/steps_view.h"
#include "chrome/browser/ui/munkin/agents/widget_theme.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "chrome/grit/generated_resources.h"
#include "components/javascript_dialogs/app_modal_dialog_manager.h"
#include "components/strings/grit/components_strings.h"
#include "components/url_formatter/url_formatter.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/file_select_listener.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/ui_base_types.h"
#include "ui/color/color_id.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/fill_layout.h"
#include "ui/views/style/typography.h"

namespace munkin {

namespace {

constexpr int kSpacing = 8;
constexpr int kSmallSpacing = 4;
constexpr int kIconSize = 16;
constexpr int kRadius = 10;
// It has the color of who is in control.
constexpr int kFrameWidth = 2;

constexpr gfx::Size kInitialSize(960, 700);
constexpr gfx::Size kMinimumSize(420, 300);

// How the pages of the agents are, and what goes under them with all of them.
constexpr gfx::Size kPageShape(16, 10);
constexpr int kCellTextHeight = 60;

constexpr int kDockWidth = 264;
constexpr int kPopupWidth = 304;
constexpr int kPopupHeight = 340;
constexpr int kPopupMargin = 10;

constexpr base::TimeDelta kPeriod = base::Milliseconds(33);
constexpr base::TimeDelta kGridPeriod = base::Milliseconds(200);

constexpr base::TimeDelta kTimeToMark = base::Milliseconds(1600);
constexpr base::TimeDelta kTimeToMarkChosen = base::Seconds(5);

std::u16string GetText(int id) {
  return l10n_util::GetStringUTF16(id);
}

// The dialogs of a page while the person uses it are the ones of any page.
class PersonHelper : public AgentPage::Helper {
 public:
  static PersonHelper* Get() {
    static base::NoDestructor<PersonHelper> helper;
    return helper.get();
  }

  // AgentPage::Helper:
  void RunFileChooser(content::RenderFrameHost* render_frame_host,
                      scoped_refptr<content::FileSelectListener> listener,
                      const blink::mojom::FileChooserParams& params) override {
    FileSelectHelper::RunFileChooser(render_frame_host, std::move(listener),
                                     params);
  }
  content::JavaScriptDialogManager* GetDialogManager() override {
    return javascript_dialogs::AppModalDialogManager::GetInstance();
  }
  void LetGo(content::WebContents* contents) override {
    callbacks_.Notify(contents);
  }

  // Runs `callback` when a window can't have some contents anymore.
  base::CallbackListSubscription RegisterLetGo(
      base::RepeatingCallback<void(content::WebContents*)> callback) {
    return callbacks_.Add(std::move(callback));
  }

 private:
  base::RepeatingCallbackList<void(content::WebContents*)> callbacks_;
};

std::unique_ptr<views::Label> CreateLabel(int style) {
  auto label = std::make_unique<views::Label>(
      std::u16string(), views::style::CONTEXT_DIALOG_BODY_TEXT, style);
  label->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
  return label;
}

void SetTextOf(views::LabelButton* button, const std::u16string& text) {
  // It would lay everything out.
  if (button->GetText() != text) {
    button->SetText(text);
  }
}

// The agents that there's something to see of.
std::vector<Agent*> GetStarted(AgentsService& service) {
  std::vector<Agent*> started;
  for (const std::unique_ptr<Agent>& agent : service.agents()) {
    if (agent->HasStarted()) {
      started.push_back(agent.get());
    }
  }
  return started;
}

}  // namespace

// What's under the header: the page, with the steps over it or at its side.
class AgentWindow::Middle : public views::View {
  METADATA_HEADER(Middle, views::View)

 public:
  void set_steps(views::View* steps) { steps_ = steps; }

  void SetDocked(bool is_docked) {
    if (is_docked_ != is_docked) {
      is_docked_ = is_docked;
      InvalidateLayout();
    }
  }

  // views::View:
  void Layout(PassKey) override {
    gfx::Rect bounds = GetContentsBounds();
    if (steps_ && steps_->GetVisible()) {
      gfx::Rect steps = bounds;
      if (is_docked_) {
        steps.set_width(std::min(kDockWidth, bounds.width() / 2));
        steps.set_x(bounds.right() - steps.width());
        bounds.set_width(bounds.width() - steps.width());
      } else {
        steps.Inset(kPopupMargin);
        const gfx::Size size(std::min(kPopupWidth, steps.width()),
                             std::min(kPopupHeight, steps.height()));
        steps = gfx::Rect(steps.right() - size.width(),
                          steps.bottom() - size.height(), size.width(),
                          size.height());
      }
      steps_->SetBoundsRect(GetMirroredRect(steps));
    }
    for (views::View* const child : children()) {
      if (child != steps_) {
        child->SetBoundsRect(GetMirroredRect(bounds));
      }
    }
  }

 private:
  raw_ptr<views::View> steps_ = nullptr;
  bool is_docked_ = false;
};

BEGIN_METADATA(AgentWindow, Middle)
END_METADATA

// One of the agents, when it shows all of them.
class AgentWindow::Cell : public views::Button {
  METADATA_HEADER(Cell, views::Button)

 public:
  Cell(Agent& agent, PressedCallback pressed)
      : views::Button(std::move(pressed)), agent_(agent.GetWeakPtr()) {
    auto* const layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(kSpacing),
        kSmallSpacing));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    mirror_ = AddChildView(std::make_unique<PageMirror>(kGridPeriod));
    mirror_->SetCanProcessEventsWithinSubtree(false);
    layout->SetFlexForView(mirror_, 1);
    name_ = AddChildView(CreateLabel(views::style::STYLE_EMPHASIZED));
    now_ = AddChildView(CreateLabel(views::style::STYLE_SECONDARY));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::FocusRing::Install(this);
    SetBackground(
        views::CreateRoundedRectBackground(ui::kColorSysSurface3, kRadius));
  }

  Agent* agent() const { return agent_.get(); }

  void Update() {
    AgentPage* const page = agent_->GetCurrentPage();
    mirror_->SetContents(page ? page->web_contents() : nullptr);
    name_->SetText(GetAgentName(*agent_));
    now_->SetText(DescribeNow(*agent_));
    GetViewAccessibility().SetName(l10n_util::GetStringFUTF16(
        IDS_MUNKIN_AGENTS_WATCH_MENU_AGENT, std::u16string(name_->GetText()),
        std::u16string(now_->GetText())));
  }

 private:
  const base::WeakPtr<Agent> agent_;
  raw_ptr<PageMirror> mirror_;
  raw_ptr<views::Label> name_;
  raw_ptr<views::Label> now_;
};

BEGIN_METADATA(AgentWindow, Cell)
END_METADATA

namespace {

class RootView : public views::BoxLayoutView {
  METADATA_HEADER(RootView, views::BoxLayoutView)

 public:
  // views::BoxLayoutView:
  gfx::Size GetMinimumSize() const override { return kMinimumSize; }
};

BEGIN_METADATA(RootView)
END_METADATA

// As many columns as rows, or one more.
class GridView : public views::View {
  METADATA_HEADER(GridView, views::View)

 public:
  // views::View:
  void Layout(PassKey) override {
    const int count = static_cast<int>(children().size());
    if (!count) {
      return;
    }
    const int columns = static_cast<int>(std::ceil(std::sqrt(count)));
    const int rows = (count + columns - 1) / columns;
    const gfx::Rect bounds = GetContentsBounds();
    const int width = (bounds.width() - kSpacing * (columns - 1)) / columns;
    // Not taller than what the picture of the page takes.
    const int height = std::min(
        (bounds.height() - kSpacing * (rows - 1)) / rows,
        width * kPageShape.height() / kPageShape.width() + kCellTextHeight);
    for (int i = 0; i < count; ++i) {
      children()[i]->SetBoundsRect(GetMirroredRect(gfx::Rect(
          bounds.x() + i % columns * (width + kSpacing),
          bounds.y() + i / columns * (height + kSpacing), width, height)));
    }
  }
};

BEGIN_METADATA(GridView)
END_METADATA

}  // namespace

// Chooses one of the pages of the agent.
class AgentWindow::PageButton : public views::LabelButton {
  METADATA_HEADER(PageButton, views::LabelButton)

 public:
  PageButton(std::string page, PressedCallback pressed)
      : views::LabelButton(std::move(pressed)), page_(std::move(page)) {
    SetMaxSize(gfx::Size(180, 0));
    SetElideBehavior(gfx::ELIDE_TAIL);
    SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(4, 10)));
    views::FocusRing::Install(this);
  }

  const std::string& page() const { return page_; }

  void SetChosen(bool is_chosen) {
    SetBackground(is_chosen ? views::CreateRoundedRectBackground(
                                  ui::kColorSysTonalContainer, kRadius)
                            : nullptr);
    GetViewAccessibility().SetIsSelected(is_chosen);
  }

 private:
  const std::string page_;
};

BEGIN_METADATA(AgentWindow, PageButton)
END_METADATA

AgentWindow::AgentWindow(AgentsService* service,
                         Delegate* delegate,
                         const gfx::Rect& bounds)
    : service_(*service), delegate_(*delegate) {
  const auto pressed = [this](void (AgentWindow::*method)()) {
    return base::BindRepeating(method, base::Unretained(this));
  };

  auto root = std::make_unique<RootView>();
  root->SetOrientation(views::BoxLayout::Orientation::kVertical);
  root->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
  root->SetBackground(views::CreateSolidBackground(ui::kColorSysSurface));

  auto* const header =
      root->AddChildView(std::make_unique<views::BoxLayoutView>());
  header->SetInsideBorderInsets(gfx::Insets::VH(6, 10));
  header->SetBetweenChildSpacing(kSpacing);
  header->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
  auto back = views::CreateVectorImageButtonWithNativeTheme(
      base::BindRepeating(&AgentWindow::SetAgent, base::Unretained(this),
                          nullptr),
      kGridViewIcon, kIconSize);
  back->SetTooltipText(GetText(IDS_MUNKIN_AGENTS_WATCH_SEE_ALL));
  back_button_ = header->AddChildView(std::move(back));
  space_dot_ = header->AddChildView(CreateLabel(views::style::STYLE_PRIMARY));
  space_dot_->SetText(u"\u25CF");
  space_dot_->SetAutoColorReadabilityEnabled(false);
  space_dot_->GetViewAccessibility().SetIsIgnored(true);
  name_ = header->AddChildView(CreateLabel(views::style::STYLE_EMPHASIZED));
  place_ = header->AddChildView(CreateLabel(views::style::STYLE_SECONDARY));
  place_->SetElideBehavior(gfx::ELIDE_TAIL);
  header->SetFlexForView(place_, 1);
  control_label_ =
      header->AddChildView(CreateLabel(views::style::STYLE_EMPHASIZED));
  control_label_->SetText(GetText(IDS_MUNKIN_AGENTS_WATCH_IN_CONTROL));
  control_label_->SetEnabledColor(ui::kColorAlertMediumSeverityText);
  on_top_button_ = header->AddChildView(
      views::CreateVectorToggleImageButton(pressed(&AgentWindow::ToggleOnTop)));
  views::SetImageFromVectorIconWithColor(
      on_top_button_, kKeepIcon, kIconSize,
      views::IconColors(ui::kColorIcon, ui::kColorIconDisabled));
  views::SetToggledImageFromVectorIconWithColor(
      on_top_button_, kKeepIcon, kIconSize,
      views::IconColors(ui::kColorSysPrimary, ui::kColorIconDisabled));
  on_top_button_->SetTooltipText(GetText(IDS_MUNKIN_AGENTS_WATCH_ON_TOP));
  on_top_button_->SetToggledTooltipText(
      GetText(IDS_MUNKIN_AGENTS_WATCH_ON_TOP));
  on_top_button_->GetViewAccessibility().SetName(
      GetText(IDS_MUNKIN_AGENTS_WATCH_ON_TOP));

  page_buttons_ = root->AddChildView(std::make_unique<views::BoxLayoutView>());
  page_buttons_->SetInsideBorderInsets(gfx::Insets::TLBR(0, 8, 6, 8));
  page_buttons_->SetBetweenChildSpacing(kSmallSpacing);

  middle_ = root->AddChildView(std::make_unique<Middle>());
  root->SetFlexForView(middle_, 1);
  no_pages_ = middle_->AddChildView(CreateLabel(views::style::STYLE_SECONDARY));
  no_pages_->SetText(GetText(IDS_MUNKIN_AGENTS_WATCH_NO_PAGES));
  no_pages_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
  mirror_ = middle_->AddChildView(std::make_unique<PageMirror>(kPeriod));
  mirror_->SetBackground(views::CreateSolidBackground(ui::kColorSysSurface3));
  web_view_ = middle_->AddChildView(
      std::make_unique<views::WebView>(service->profile()));
  web_view_->SetVisible(false);
  let_go_subscription_ = PersonHelper::Get()->RegisterLetGo(base::BindRepeating(
      [](views::WebView* view, content::WebContents* contents) {
        if (view->web_contents() == contents) {
          view->SetWebContents(nullptr);
        }
      },
      // It's gone before the view.
      base::Unretained(web_view_)));
  steps_ = middle_->AddChildView(std::make_unique<StepsView>(
      base::BindRepeating(&AgentWindow::ChooseStep, base::Unretained(this)),
      pressed(&AgentWindow::ToggleDock), pressed(&AgentWindow::ToggleSteps)));
  steps_->SetVisible(false);
  middle_->set_steps(steps_);

  auto grid = std::make_unique<GridView>();
  grid->SetBorder(views::CreateEmptyBorder(gfx::Insets(kSpacing)));
  grid_ = root->AddChildView(std::move(grid));
  root->SetFlexForView(grid_, 1);

  bar_ = root->AddChildView(std::make_unique<views::BoxLayoutView>());
  bar_->SetInsideBorderInsets(gfx::Insets::VH(kSpacing, 10));
  bar_->SetBetweenChildSpacing(kSpacing);
  bar_->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
  now_ = bar_->AddChildView(
      std::make_unique<views::LabelButton>(pressed(&AgentWindow::ToggleSteps)));
  now_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  now_->SetElideBehavior(gfx::ELIDE_TAIL);
  now_->SetImageModel(
      views::Button::STATE_NORMAL,
      ui::ImageModel::FromVectorIcon(vector_icons::kKeyboardArrowUpIcon,
                                     ui::kColorIcon, kIconSize));
  now_->SetTooltipText(GetText(IDS_MUNKIN_AGENTS_WATCH_STEPS));
  views::FocusRing::Install(now_);
  bar_->SetFlexForView(now_, 1);
  const auto add_button = [&](void (AgentWindow::*method)()) {
    return bar_->AddChildView(std::make_unique<views::MdTextButton>(
        pressed(method), std::u16string()));
  };
  answer_button_ = add_button(&AgentWindow::Answer);
  answer_button_->SetText(GetText(IDS_MUNKIN_AGENTS_WATCH_ANSWER));
  answer_button_->SetStyle(ui::ButtonStyle::kProminent);
  control_button_ = add_button(&AgentWindow::ToggleControl);
  keep_button_ = add_button(&AgentWindow::Keep);
  keep_button_->SetText(GetText(IDS_MUNKIN_AGENTS_WATCH_KEEP));
  keep_button_->SetTooltipText(GetText(IDS_MUNKIN_AGENTS_WATCH_KEEP_HELP));
  pause_button_ = add_button(&AgentWindow::TogglePause);
  stop_button_ = add_button(&AgentWindow::ToggleStop);

  root_ = SetContentsView(std::move(root));
  SetHasWindowSizeControls(true);
  SetIcon(ui::ImageModel::FromVectorIcon(kBrowserLogoOldIcon, ui::kColorIcon,
                                         kIconSize));
  SetShowIcon(true);

  widget_ = std::make_unique<views::Widget>();
  views::Widget::InitParams params(
      views::Widget::InitParams::CLIENT_OWNS_WIDGET);
  params.delegate = this;
  params.name = "MunkinAgentWindow";
  widget_->Init(std::move(params));
  widget_->MakeCloseSynchronous(
      base::BindOnce(&AgentWindow::OnClosed, base::Unretained(this)));
  if (bounds.IsEmpty()) {
    widget_->CenterWindow(kInitialSize);
  } else {
    widget_->SetBoundsConstrained(bounds);
  }

  ThemeService* const theme =
      ThemeServiceFactory::GetForProfile(service->profile());
  theme_observation_.Observe(theme);
  UseThemeOf(*theme, *widget_);

  activity_subscription_ = service->RegisterActivity(
      base::BindRepeating(&AgentWindow::Update, base::Unretained(this)));
}

AgentWindow::~AgentWindow() {
  GiveBack();
  root_ = nullptr;
  back_button_ = nullptr;
  space_dot_ = nullptr;
  name_ = nullptr;
  place_ = nullptr;
  control_label_ = nullptr;
  on_top_button_ = nullptr;
  page_buttons_ = nullptr;
  middle_ = nullptr;
  mirror_ = nullptr;
  let_go_subscription_ = {};
  web_view_ = nullptr;
  no_pages_ = nullptr;
  steps_ = nullptr;
  grid_ = nullptr;
  bar_ = nullptr;
  now_ = nullptr;
  answer_button_ = nullptr;
  control_button_ = nullptr;
  keep_button_ = nullptr;
  pause_button_ = nullptr;
  stop_button_ = nullptr;
  widget_.reset();
}

void AgentWindow::Show(Agent* agent) {
  SetAgent(agent);
  if (widget_->IsMinimized()) {
    widget_->Restore();
  }
  widget_->Show();
  widget_->Activate();
}

void AgentWindow::ShowPageOf(Agent& agent, const std::string& page) {
  Show(&agent);
  ChoosePage(page);
}

void AgentWindow::ShowInControl(Agent& agent, const std::string& page) {
  Show(&agent);
  if (AgentPage* const found = agent.pages().Find(page);
      found && !found->helper()) {
    TakeControl(*found);
  }
}

gfx::Rect AgentWindow::GetBounds() const {
  return widget_->GetRestoredBounds();
}

void AgentWindow::OnThemeChanged() {
  UseThemeOf(*theme_observation_.GetSource(), *widget_);
}

void AgentWindow::OnClosed(views::Widget::ClosedReason reason) {
  delegate_->OnWindowClosed();
}

void AgentWindow::SetAgent(Agent* agent) {
  if (shows_all_ == !agent && agent_.get() == agent) {
    Update();
    return;
  }
  GiveBack();
  shows_all_ = !agent;
  agent_ = agent ? agent->GetWeakPtr() : nullptr;
  chosen_page_.clear();
  marked_step_ =
      agent && agent->HasStarted() ? agent->steps().all().back().id : 0;
  steps_->Clear();
  grid_->RemoveAllChildViews();
  watches_.clear();
  if (agent) {
    watches_.push_back(agent->Watch());
  }
  Update();
}

void AgentWindow::SetAgentLater(base::WeakPtr<Agent> agent) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<AgentWindow> window, base::WeakPtr<Agent> agent) {
            if (window && agent) {
              window->SetAgent(agent.get());
            }
          },
          weak_factory_.GetWeakPtr(), std::move(agent)));
}

void AgentWindow::Update() {
  // In case it closes.
  const base::WeakPtr<AgentWindow> self = weak_factory_.GetWeakPtr();
  if (shows_all_) {
    UpdateGrid();
  } else if (agent_) {
    UpdateAgent();
  } else {
    // The person has taken everything away from it.
    delegate_->OnWindowClosed();
  }
  if (!self) {
    return;
  }
  for (views::View* const view :
       {static_cast<views::View*>(space_dot_),
        static_cast<views::View*>(middle_), static_cast<views::View*>(bar_)}) {
    view->SetVisible(!shows_all_);
  }
  grid_->SetVisible(shows_all_);
}

void AgentWindow::UpdateGrid() {
  const std::vector<Agent*> agents = GetStarted(*service_);
  if (!std::ranges::equal(agents, grid_->children(), {}, {},
                          [](const views::View* view) {
                            return static_cast<const Cell*>(view)->agent();
                          })) {
    grid_->RemoveAllChildViews();
    watches_.clear();
    for (Agent* const agent : agents) {
      grid_->AddChildView(std::make_unique<Cell>(
          *agent,
          base::BindRepeating(&AgentWindow::SetAgentLater,
                              base::Unretained(this), agent->GetWeakPtr())));
      watches_.push_back(agent->Watch());
    }
  }
  for (views::View* const view : grid_->children()) {
    static_cast<Cell*>(view)->Update();
  }
  const std::u16string title = GetText(IDS_MUNKIN_AGENTS_WATCH_ALL_TITLE);
  SetTitle(title);
  name_->SetText(title);
  place_->SetText(std::u16string());
  place_->SetCustomTooltipText(std::u16string());
  back_button_->SetVisible(false);
  control_label_->SetVisible(false);
  page_buttons_->SetVisible(false);
  ShowPage(nullptr);
}

void AgentWindow::UpdateAgent() {
  Agent& agent = *agent_;
  AgentPage* const page = GetPage(agent);
  UpdateHeader(agent, page);
  UpdatePageButtons(agent, page);
  ShowPage(page);
  UpdateSteps(agent, page);
  UpdateBar(agent, page);
}

void AgentWindow::UpdateHeader(Agent& agent, AgentPage* page) {
  const std::u16string name = GetAgentName(agent);
  SetTitle(l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_TITLE, name));
  back_button_->SetVisible(GetStarted(*service_).size() > 1);
  name_->SetText(name);

  std::vector<std::u16string> place;
  if (const AgentProfile* const profile = agent.GetProfile()) {
    place.push_back(base::UTF8ToUTF16(profile->name));
  }
  switch (agent.mode()) {
    case AgentMode::kSupervised:
      break;
    case AgentMode::kBrowse:
      place.push_back(GetText(IDS_MUNKIN_AGENTS_MODE_BROWSE));
      break;
    case AgentMode::kAuto:
      place.push_back(GetText(IDS_MUNKIN_AGENTS_MODE_AUTO));
      break;
    case AgentMode::kFull:
      place.push_back(GetText(IDS_MUNKIN_AGENTS_MODE_FULL));
      break;
  }
  std::optional<SkColor> color;
  if (page) {
    const SpacesService* const spaces =
        SpacesServiceFactory::GetForProfile(service_->profile());
    if (const std::optional<size_t> index =
            spaces ? spaces->GetIndex(page->space()) : std::nullopt) {
      place.push_back(spaces->GetDisplayName(*index));
      if (const std::optional<Theme>& theme = spaces->spaces()[*index].theme;
          theme && !theme->colors.empty()) {
        color = theme->colors[0];
      }
    }
    if (const GURL& url = page->web_contents()->GetVisibleURL();
        !url.is_empty()) {
      place.push_back(url_formatter::FormatUrl(url));
    }
  }
  std::u16string text;
  for (const std::u16string& part : place) {
    base::StrAppend(&text, {text.empty() ? u"" : u"  \u00B7  ", part});
  }
  place_->SetText(text);
  place_->SetCustomTooltipText(text);
  if (color) {
    space_dot_->SetEnabledColor(*color);
  } else {
    space_dot_->SetEnabledColor(ui::kColorSysPrimary);
  }

  const bool is_in_control = page && page->helper();
  control_label_->SetVisible(is_in_control);
  root_->SetBorder(views::CreateSolidBorder(
      kFrameWidth, is_in_control ? ui::kColorAlertMediumSeverityIcon
                                 : ui::kColorSysSurface));
}

void AgentWindow::UpdatePageButtons(Agent& agent, AgentPage* page) {
  // The person can't use the ones of the agent while they have others.
  const bool is_in_control = page && page->helper();
  std::vector<AgentPage*> pages;
  for (const std::unique_ptr<AgentPage>& each : agent.pages().pages()) {
    if (!is_in_control || each->helper()) {
      pages.push_back(each.get());
    }
  }
  if (!std::ranges::equal(pages, page_buttons_->children(), {}, &AgentPage::id,
                          [](const views::View* view) {
                            return static_cast<const PageButton*>(view)->page();
                          })) {
    page_buttons_->RemoveAllChildViews();
    for (const AgentPage* const each : pages) {
      page_buttons_->AddChildView(std::make_unique<PageButton>(
          each->id(), base::BindRepeating(&AgentWindow::ChoosePage,
                                          base::Unretained(this), each->id())));
    }
  }
  for (size_t i = 0; i < pages.size(); ++i) {
    auto* const button =
        static_cast<PageButton*>(page_buttons_->children()[i].get());
    const std::u16string& title = pages[i]->web_contents()->GetTitle();
    // One that has just opened doesn't have any yet.
    SetTextOf(button, title.empty() ? GetText(IDS_DEFAULT_TAB_TITLE) : title);
    button->SetChosen(pages[i] == page);
  }
  page_buttons_->SetVisible(pages.size() > 1);
}

void AgentWindow::ShowPage(AgentPage* page) {
  const bool is_in_control = page && page->helper();
  content::WebContents* const contents = page ? page->web_contents() : nullptr;
  if (web_view_->web_contents() != (is_in_control ? contents : nullptr)) {
    web_view_->SetWebContents(is_in_control ? contents : nullptr);
    if (is_in_control && widget_->IsActive()) {
      web_view_->RequestFocus();
    }
  }
  web_view_->SetVisible(is_in_control);
  mirror_->SetContents(is_in_control ? nullptr : contents);
  mirror_->SetVisible(contents && !is_in_control);
  no_pages_->SetVisible(!contents);
}

void AgentWindow::UpdateBar(Agent& agent, AgentPage* page) {
  const bool is_in_control = page && page->helper();
  const bool is_stopped = agent.order() == Agent::Order::kStop;
  const bool has_program = agent.is_connected();
  SetTextOf(now_, DescribeNow(agent));
  answer_button_->SetVisible(agent.questions().pending() && !is_in_control);
  SetTextOf(control_button_,
            GetText(is_in_control ? IDS_MUNKIN_AGENTS_WATCH_GIVE_BACK
                                  : IDS_MUNKIN_AGENTS_WATCH_TAKE));
  control_button_->SetVisible(page);
  keep_button_->SetVisible(is_in_control);
  SetTextOf(pause_button_,
            GetText(agent.is_paused() ? IDS_MUNKIN_AGENTS_WATCH_RESUME
                                      : IDS_MUNKIN_AGENTS_WATCH_PAUSE));
  pause_button_->SetVisible(has_program && !is_in_control && !is_stopped);
  SetTextOf(stop_button_, GetText(is_stopped ? IDS_MUNKIN_AGENTS_WATCH_AGAIN
                                             : IDS_MUNKIN_AGENTS_WATCH_STOP));
  stop_button_->SetVisible(has_program && !is_in_control);
}

void AgentWindow::UpdateSteps(Agent& agent, AgentPage* page) {
  // The page itself is always over what there is on it.
  const bool is_in_control = page && page->helper();
  const bool is_docked = is_docked_ || is_in_control;
  steps_->SetVisible(shows_steps_);
  steps_->SetDocked(is_docked, is_in_control);
  steps_->SetBackground(views::CreateRoundedRectBackground(
      ui::kColorSysSurface2, is_docked ? 0 : kRadius));
  steps_->SetBorder(
      is_docked
          ? views::CreateSolidSidedBorder(gfx::Insets::TLBR(0, 1, 0, 0),
                                          ui::kColorSysDivider)
          : views::CreateRoundedRectBorder(1, kRadius, ui::kColorSysDivider));
  middle_->SetDocked(is_docked);
  if (shows_steps_) {
    steps_->Update(agent.steps());
  }

  if (!page || is_in_control) {
    return;
  }
  for (const AgentStep& step : agent.steps().all()) {
    if (step.id > marked_step_ && !step.bounds.IsEmpty()) {
      marked_step_ = step.id;
      if (step.page == page->id()) {
        mirror_->Mark(step.bounds, kTimeToMark);
      }
    }
  }
}

AgentPage* AgentWindow::GetPage(Agent& agent) const {
  AgentPage* const current = agent.GetCurrentPage();
  AgentPage* const chosen = agent.pages().Find(chosen_page_);
  // The ones of the person go first.
  return chosen && (chosen->helper() || !current->helper()) ? chosen : current;
}

void AgentWindow::ToggleOnTop() {
  is_on_top_ = !is_on_top_;
  on_top_button_->SetToggled(is_on_top_);
  widget_->SetZOrderLevel(is_on_top_ ? ui::ZOrderLevel::kFloatingWindow
                                     : ui::ZOrderLevel::kNormal);
}

void AgentWindow::ToggleSteps() {
  shows_steps_ = !shows_steps_;
  if (!shows_steps_) {
    mirror_->ClearMark();
    now_->RequestFocus();
  }
  Update();
}

void AgentWindow::ToggleDock() {
  is_docked_ = !is_docked_;
  Update();
}

void AgentWindow::ChoosePage(const std::string& page) {
  if (!agent_) {
    return;
  }
  const AgentPage* const current = agent_->GetCurrentPage();
  // Choosing the one that the agent uses is following it again.
  chosen_page_ = current && current->id() == page ? std::string() : page;
  mirror_->ClearMark();
  Update();
}

void AgentWindow::ChooseStep(int id) {
  const AgentStep* const step = agent_ ? agent_->steps().Find(id) : nullptr;
  AgentPage* const page = step ? agent_->pages().Find(step->page) : nullptr;
  if (!page || !step->ref || GetPage(*agent_)->helper()) {
    return;
  }
  if (page != GetPage(*agent_)) {
    ChoosePage(page->id());
  }
  page->driver().Find(
      step->ref, base::BindOnce(
                     [](base::WeakPtr<AgentWindow> window, std::string page,
                        std::optional<gfx::Rect> bounds) {
                       if (!window || !window->agent_ || !bounds) {
                         return;
                       }
                       const AgentPage* const shown =
                           window->GetPage(*window->agent_);
                       if (shown && shown->id() == page) {
                         window->mirror_->Mark(*bounds, kTimeToMarkChosen);
                       }
                     },
                     weak_factory_.GetWeakPtr(), page->id()));
}

void AgentWindow::ToggleControl() {
  AgentPage* const page = agent_ ? GetPage(*agent_) : nullptr;
  if (!page) {
    return;
  }
  if (page->helper()) {
    GiveBack();
    Update();
  } else {
    TakeControl(*page);
  }
}

void AgentWindow::TakeControl(AgentPage& page) {
  agent_->pages().GiveToPerson(page, PersonHelper::Get());
  chosen_page_.clear();
  Update();
  web_view_->RequestFocus();
}

void AgentWindow::GiveBack() {
  if (!agent_) {
    return;
  }
  AgentPage* const current = agent_->GetCurrentPage();
  if (!current || !current->helper()) {
    return;
  }
  const AgentQuestion* const question = agent_->questions().pending();
  const AgentPage* const asked =
      question && question->kind == AgentQuestion::Kind::kHelp
          ? agent_->pages().Find(question->page)
          : nullptr;
  // They have done what it asked for.
  const int answered = asked && asked->helper() ? question->id : 0;
  web_view_->SetWebContents(nullptr);
  agent_->pages().TakeBack();
  if (answered) {
    service_->Reply(answered, AgentReply::kOnce);
  }
}

void AgentWindow::Keep() {
  AgentPage* const page = agent_ ? GetPage(*agent_) : nullptr;
  if (!page || !page->helper()) {
    return;
  }
  if (tabs::TabInterface* const tab = agent_->pages().GetTab(*page)) {
    agent_->pages().ReturnTab(*page, MakeTakenBackError());
    ActivateTab(tab);
    Update();
    return;
  }
  const std::string space = page->space();
  web_view_->SetWebContents(nullptr);
  AddTabInSpace(service_->profile(), space, agent_->pages().GiveAway(*page));
  Update();
}

void AgentWindow::TogglePause() {
  if (!agent_) {
    return;
  }
  if (agent_->is_paused()) {
    agent_->Work();
  } else {
    agent_->Wait();
  }
}

void AgentWindow::ToggleStop() {
  if (!agent_) {
    return;
  }
  if (agent_->order() == Agent::Order::kStop) {
    agent_->Work();
  } else {
    agent_->Stop();
  }
}

void AgentWindow::Answer() {
  if (agent_) {
    delegate_->ShowQuestionOf(*agent_, answer_button_);
  }
}

}  // namespace munkin
