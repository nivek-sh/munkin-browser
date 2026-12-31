// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/question_bubble.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_pages.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/question_text.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/munkin/agents/agents_presence.h"
#include "chrome/browser/ui/munkin/agents/space_tabs.h"
#include "chrome/browser/ui/munkin/agents/widget_theme.h"
#include "chrome/browser/ui/munkin/dialogs/file_chooser.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/color/color_id.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/range/range.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/link.h"
#include "ui/views/controls/styled_label.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

using Kind = AgentQuestion::Kind;

constexpr int kWidth = 380;
constexpr int kSpacing = 12;
constexpr int kSmallSpacing = 8;
constexpr int kRadius = 8;
constexpr int kIconSize = 20;

// The person may be in the middle of a click when there's another question.
constexpr base::TimeDelta kTimeToRead = base::Milliseconds(500);

std::u16string GetText(int id) {
  return l10n_util::GetStringUTF16(id);
}

class QuestionView : public views::BoxLayoutView {
  METADATA_HEADER(QuestionView, views::BoxLayoutView)

 public:
  // It starts with the question with the id `first`, if it's there.
  QuestionView(AgentsService* service, int first)
      : service_(*service), first_(first) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetBetweenChildSpacing(kSpacing);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
    subscription_ = service->RegisterChanged(base::BindRepeating(
        &QuestionView::ShowPending, base::Unretained(this)));
    ShowPending();
  }
  ~QuestionView() override = default;

  void set_bubble(views::BubbleDialogDelegate* bubble) { bubble_ = bubble; }

  // views::BoxLayoutView:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(
        kWidth, GetLayoutManager()->GetPreferredHeightForWidth(this, kWidth));
  }

  // The one that does nothing if it's pressed without reading.
  views::View* GetSafeButton() { return no_button_; }

 private:
  // Shows the oldest question, unless the one that is there still waits.
  void ShowPending() {
    const std::vector<AgentsService::Question> questions =
        service_->GetQuestions();
    if (questions.empty()) {
      id_ = 0;
      if (GetWidget()) {
        GetWidget()->Close();
      }
      return;
    }
    if (std::ranges::any_of(questions, [&](const auto& each) {
          return each.question->id == id_;
        })) {
      return;
    }
    auto shown = std::ranges::find_if(questions, [&](const auto& each) {
      return each.question->id == first_;
    });
    if (shown == questions.end()) {
      shown = questions.begin();
    }
    question_ = *shown->question;
    id_ = question_.id;
    agent_ = shown->agent->GetWeakPtr();
    program_ = agent_->program();
    const AgentProfile* const profile = agent_->GetProfile();
    profile_ = profile ? profile->name : std::string();
    answers_alone_ = agent_->answers_alone();
    Build();
    if (GetWidget() && GetWidget()->IsActive()) {
      no_button_->RequestFocus();
    }
  }

  void Build() {
    shown_time_ = base::TimeTicks::Now();
    const views::FocusManager* const focus = GetFocusManager();
    const bool had_focus = focus && Contains(focus->GetFocusedView());
    no_button_ = nullptr;
    RemoveAllChildViews();
    const AuthorizedProgram* const program =
        service_->settings().FindProgram(program_);
    const QuestionText text = DescribeQuestion(service_->profile(), question_);
    AddLabel(
        GetQuestionHeader(program ? program->name : std::string(), profile_),
        views::style::STYLE_SECONDARY);
    AddSentence(text.sentence, text.parts);
    if (!text.quote.empty()) {
      AddLabel(text.quote, views::style::STYLE_PRIMARY);
    }
    for (const std::u16string& warning : text.warnings) {
      AddWarning(warning);
    }
    if (!text.file.empty()) {
      AddFile(text.file, text.file_details);
    }
    if (!text.reason.empty()) {
      AddLabel(text.reason, views::style::STYLE_SECONDARY);
    }
    if (answers_alone_) {
      AddLabel(GetText(IDS_MUNKIN_AGENTS_ASK_ALONE),
               views::style::STYLE_SECONDARY);
    }
    buttons_ = AddChildView(std::make_unique<views::BoxLayoutView>());
    buttons_->SetBetweenChildSpacing(kSmallSpacing);
    AddButtons();
    AddLastingAnswers();
    if (HasAgentPage()) {
      AddLink(GetText(IDS_MUNKIN_AGENTS_ASK_SEE))
          ->SetCallback(base::BindRepeating(&QuestionView::SeePage,
                                            base::Unretained(this)));
    }
    if (had_focus && no_button_) {
      no_button_->RequestFocus();
    }
    PreferredSizeChanged();
    GetViewAccessibility().AnnounceText(sentence_);
  }

  void AddLabel(const std::u16string& text, int style) {
    auto* const label = AddChildView(std::make_unique<views::Label>(
        text, views::style::CONTEXT_DIALOG_BODY_TEXT, style));
    label->SetMultiLine(true);
    label->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
    // There may be words that don't fit in a line.
    label->SetAllowCharacterBreak(true);
  }

  // Adds a sentence with what it's about in bold.
  void AddSentence(int id, const std::vector<std::u16string>& parts) {
    std::vector<size_t> offsets;
    sentence_ = l10n_util::GetStringFUTF16(id, parts, &offsets);
    auto* const label = AddChildView(std::make_unique<views::StyledLabel>());
    label->SetText(sentence_);
    label->SetTextContext(views::style::CONTEXT_DIALOG_BODY_TEXT);
    views::StyledLabel::RangeStyleInfo bold;
    bold.text_style = views::style::STYLE_EMPHASIZED;
    for (size_t i = 0; i < parts.size(); ++i) {
      if (!parts[i].empty()) {
        label->AddStyleRange(
            gfx::Range(offsets[i], offsets[i] + parts[i].size()), bold);
      }
    }
  }

  void AddWarning(const std::u16string& text) {
    auto* const row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetBetweenChildSpacing(kSmallSpacing);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStart);
    row->AddChildView(
        std::make_unique<views::ImageView>(ui::ImageModel::FromVectorIcon(
            vector_icons::kWarningIcon, ui::kColorAlertMediumSeverityIcon,
            kIconSize)));
    auto* const label = row->AddChildView(std::make_unique<views::Label>(
        text, views::style::CONTEXT_DIALOG_BODY_TEXT));
    label->SetMultiLine(true);
    label->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
    label->SetAllowCharacterBreak(true);
    row->SetFlexForView(label, 1);
  }

  void AddFile(const std::u16string& name, const std::u16string& details) {
    auto* const box = AddChildView(std::make_unique<views::BoxLayoutView>());
    box->SetInsideBorderInsets(gfx::Insets(kSpacing));
    box->SetBetweenChildSpacing(kSpacing);
    box->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    box->SetBackground(
        views::CreateRoundedRectBackground(ui::kColorSysSurface3, kRadius));
    box->AddChildView(
        std::make_unique<views::ImageView>(ui::ImageModel::FromVectorIcon(
            vector_icons::kDraftIcon, ui::kColorIcon, kIconSize)));
    auto* const column =
        box->AddChildView(std::make_unique<views::BoxLayoutView>());
    column->SetOrientation(views::BoxLayout::Orientation::kVertical);
    column->SetCrossAxisAlignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    box->SetFlexForView(column, 1);
    const auto add = [&](const std::u16string& text, int style) {
      auto* const label = column->AddChildView(std::make_unique<views::Label>(
          text, views::style::CONTEXT_DIALOG_BODY_TEXT, style));
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      label->SetMultiLine(true);
      label->SetAllowCharacterBreak(true);
    };
    add(name, views::style::STYLE_EMPHASIZED);
    add(details, views::style::STYLE_SECONDARY);
  }

  void AddButtons() {
    switch (question_.kind) {
      case Kind::kVisit:
      case Kind::kFrame:
      case Kind::kRead:
        AddReply(IDS_MUNKIN_AGENTS_ASK_WHILE_CONNECTED,
                 AgentReply::kWhileConnected)
            ->SetStyle(ui::ButtonStyle::kTonal);
        AddReply(IDS_MUNKIN_AGENTS_ASK_ONCE, AgentReply::kOnce);
        break;
      case Kind::kUse:
      case Kind::kSend:
        AddReply(IDS_MUNKIN_AGENTS_ASK_ALLOW, AgentReply::kOnce);
        break;
      case Kind::kDialog:
        AddReply(IDS_MUNKIN_AGENTS_ASK_ACCEPT, AgentReply::kOnce);
        break;
      case Kind::kDownload:
        AddReply(IDS_MUNKIN_AGENTS_ASK_DO_DOWNLOAD, AgentReply::kOnce)
            ->SetStyle(ui::ButtonStyle::kTonal);
        break;
      case Kind::kUpload:
        if (!question_.file.empty()) {
          AddReply(IDS_MUNKIN_AGENTS_ASK_DO_UPLOAD, AgentReply::kOnce)
              ->SetStyle(ui::ButtonStyle::kTonal);
        }
        AddButton(question_.file.empty() ? IDS_MUNKIN_AGENTS_ASK_CHOOSE
                                         : IDS_MUNKIN_AGENTS_ASK_CHOOSE_OTHER,
                  &QuestionView::ChooseOther);
        break;
      case Kind::kHelp:
        if (HasAgentPage()) {
          AddButton(IDS_MUNKIN_AGENTS_WATCH_TAKE, &QuestionView::TakeControl)
              ->SetStyle(ui::ButtonStyle::kTonal);
        } else if (question_.url.SchemeIsHTTPOrHTTPS()) {
          AddButton(IDS_MUNKIN_AGENTS_ASK_OPEN, &QuestionView::OpenPage);
        }
        AddReply(IDS_MUNKIN_AGENTS_ASK_DONE, AgentReply::kOnce);
        break;
      case Kind::kPaused:
        AddReply(IDS_MUNKIN_AGENTS_ASK_GO_ON, AgentReply::kOnce);
        no_button_ =
            AddButton(IDS_MUNKIN_AGENTS_ASK_LEAVE, &QuestionView::Close);
        return;
    }
    no_button_ = AddReply(IDS_MUNKIN_AGENTS_ASK_NO, AgentReply::kNo);
  }

  // The answers that change the profile.
  void AddLastingAnswers() {
    if (CanLastWhileConnected(question_)) {
      AddLink(l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_ALWAYS,
                                         base::UTF8ToUTF16(profile_)),
              AgentReply::kAlways);
      AddLink(GetText(IDS_MUNKIN_AGENTS_ASK_NEVER), AgentReply::kNever);
    } else if (question_.kind == Kind::kUpload && !question_.file.empty()) {
      if (CanListPath(question_.file)) {
        AddLink(GetText(IDS_MUNKIN_AGENTS_ASK_ALWAYS_FILE),
                AgentReply::kAlways);
      }
      const base::FilePath folder = question_.file.DirName();
      if (CanListPath(folder)) {
        AddLink(
            l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_ALWAYS_FOLDER,
                                       folder.BaseName().LossyDisplayName()),
            AgentReply::kAlwaysFolder);
      }
    }
  }

  views::MdTextButton* AddButton(int text, void (QuestionView::*pressed)()) {
    return buttons_->AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(pressed, base::Unretained(this)), GetText(text)));
  }

  views::MdTextButton* AddReply(int text, AgentReply reply) {
    return buttons_->AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(&QuestionView::Reply, base::Unretained(this),
                            reply),
        GetText(text)));
  }

  void AddLink(const std::u16string& text, AgentReply reply) {
    AddLink(text)->SetCallback(base::BindRepeating(
        &QuestionView::Reply, base::Unretained(this), reply));
  }

  views::Link* AddLink(const std::u16string& text) {
    auto* const link = AddChildView(std::make_unique<views::Link>(
        text, views::style::CONTEXT_DIALOG_BODY_TEXT));
    link->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    link->SetMultiLine(true);
    return link;
  }

  // Whether it's about a page of the agent, and not about a tab or about one
  // that isn't open yet.
  bool HasAgentPage() const {
    return agent_ && agent_->pages().Find(question_.page);
  }

  bool IsTooSoon() const {
    return base::TimeTicks::Now() - shown_time_ < kTimeToRead;
  }

  void Reply(AgentReply reply) {
    if (IsTooSoon()) {
      return;
    }
    // Later, because it takes the button away.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&AgentsService::Reply, service_->GetWeakPtr(),
                                  id_, reply, question_.file));
  }

  void OpenPage() {
    if (!IsTooSoon()) {
      OpenTabInSpace(service_->profile(), question_.space, question_.url);
    }
  }

  void SeePage() {
    if (!IsTooSoon() && HasAgentPage()) {
      GetPresence().ShowAgent(*agent_);
    }
  }

  // The question is answered once they give it back.
  void TakeControl() {
    if (!IsTooSoon() && HasAgentPage()) {
      GetPresence().TakeControl(*agent_, question_.page);
    }
  }

  AgentsPresence& GetPresence() {
    return *AgentsPresenceFactory::GetForProfile(service_->profile());
  }

  void ChooseOther() {
    if (IsTooSoon()) {
      return;
    }
    ChooseFile(
        service_->profile(), GetWidget()->GetNativeWindow(),
        IDS_MUNKIN_AGENTS_ASK_CHOOSE,
        base::BindOnce(
            [](base::WeakPtr<QuestionView> view, int id,
               std::unique_ptr<
                   views::BubbleDialogDelegate::CloseOnDeactivatePin> pin,
               const base::FilePath& file) {
              if (view && view->id_ == id) {
                // It shows it before it goes.
                view->question_.file = file;
                view->question_.size = std::nullopt;
                view->Build();
              }
            },
            weak_factory_.GetWeakPtr(), id_,
            bubble_->PreventCloseOnDeactivate()));
  }

  void Close() {
    if (!IsTooSoon()) {
      GetWidget()->Close();
    }
  }

  const raw_ref<AgentsService> service_;
  const int first_;
  raw_ptr<views::BubbleDialogDelegate> bubble_ = nullptr;
  // The one that is shown, or 0.
  int id_ = 0;
  // With the file that the person has chosen, if it's another one.
  AgentQuestion question_;
  // The one that asks.
  base::WeakPtr<Agent> agent_;
  // The id of its program, and the name of its profile.
  std::string program_;
  std::string profile_;
  // Whether the program has answered on its own.
  bool answers_alone_ = false;
  std::u16string sentence_;
  base::TimeTicks shown_time_;
  raw_ptr<views::BoxLayoutView> buttons_ = nullptr;
  raw_ptr<views::View> no_button_ = nullptr;
  base::CallbackListSubscription subscription_;
  base::WeakPtrFactory<QuestionView> weak_factory_{this};
};

BEGIN_METADATA(QuestionView)
END_METADATA

}  // namespace

views::Widget* ShowQuestionBubble(views::View* anchor,
                                  AgentsService* service,
                                  int question) {
  auto bubble = std::make_unique<views::BubbleDialogDelegate>(
      anchor,
      anchor ? views::BubbleBorder::TOP_RIGHT
             : views::BubbleBorder::BOTTOM_RIGHT,
      views::BubbleBorder::DIALOG_SHADOW, /*autosize=*/true);
  if (!anchor) {
    bubble->set_has_parent(false);
    bubble->SetAnchorRect(
        gfx::Rect(display::Screen::Get()->GetCursorScreenPoint(), gfx::Size()));
  }
  bubble->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  bubble->SetShowCloseButton(false);
  bubble->SetAccessibleTitle(GetText(IDS_MUNKIN_AGENTS_ASK_TITLE));
  auto* const view = bubble->SetContentsView(
      std::make_unique<QuestionView>(service, question));
  view->set_bubble(bubble.get());
  bubble->SetInitiallyFocusedView(view->GetSafeButton());
  views::Widget* const widget =
      views::BubbleDialogDelegate::CreateBubbleDeprecated(
          std::move(bubble),
          views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET);
  if (!anchor) {
    // There's no window to take it from.
    UseThemeOf(*ThemeServiceFactory::GetForProfile(service->profile()),
               *widget);
  }
  widget->Show();
  return widget;
}

}  // namespace munkin
