// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/picture_methods.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/browser/ui/munkin/search/action_row.h"
#include "chrome/browser/ui/munkin/search/centered_search.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/border.h"
#include "ui/views/controls/label.h"
#include "ui/views/style/typography.h"

namespace munkin {

namespace {

constexpr char kAiId[] = "ai";
constexpr auto kNotePadding = gfx::Insets::VH(8, 12);

const TemplateURL* GetDefaultEngine(Profile* profile) {
  return TemplateURLServiceFactory::GetForProfile(profile)
      ->GetDefaultSearchProvider();
}

}  // namespace

PictureMethods::PictureMethods(BrowserWindowInterface* browser,
                               Delegate* delegate)
    : browser_(*browser),
      delegate_(*delegate),
      engines_(GetPictureEngines(browser->GetProfile())) {
  SetOrientation(views::BoxLayout::Orientation::kVertical);
  GetViewAccessibility().SetRole(ax::mojom::Role::kListBox);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_SEARCH_PICTURE_METHODS));
  Build();
}

PictureMethods::~PictureMethods() = default;

void PictureMethods::SetHasText(bool has_text) {
  if (has_text != has_text_) {
    has_text_ = has_text;
    Build();
  }
}

void PictureMethods::MoveSelection(int offset) {
  if (rows_.empty()) {
    return;
  }
  rows_[selected_]->SetSelected(false);
  selected_ = (selected_ + rows_.size() + offset) % rows_.size();
  rows_[selected_]->SetSelected(true);
  // The focus stays in the text field.
  GetViewAccessibility().AnnouncePolitely(
      rows_[selected_]->GetViewAccessibility().GetCachedName());
}

void PictureMethods::ChooseSelected() {
  if (selected_ < methods_.size()) {
    Choose(selected_);
  }
}

bool PictureMethods::ChooseAi() {
  const auto ai = std::ranges::find(methods_, Method::Kind::kAi, &Method::kind);
  if (ai == methods_.end()) {
    return false;
  }
  Choose(ai - methods_.begin());
  return true;
}

void PictureMethods::Build() {
  rows_.clear();
  RemoveAllChildViews();
  methods_.clear();

  Profile* const profile = browser_->GetProfile();
  for (size_t i = 0; i < engines_.size(); ++i) {
    methods_.push_back({Method::Kind::kEngine, i});
  }
  AiColumn* const column = AiColumn::From(&browser_.get());
  const std::optional<AgentProgram> program =
      column && column->CanOpen() ? column->GetPictureProgram() : std::nullopt;
  if (program) {
    methods_.push_back({Method::Kind::kAi});
  }
  // The last one goes first, and the rest stay where they were.
  const std::string& last = profile->GetPrefs()->GetString(kPictureMethodPref);
  std::ranges::stable_partition(methods_, [&](const Method& method) {
    return (method.kind == Method::Kind::kAi
                ? kAiId
                : engines_[method.engine].id) == last;
  });
  const TemplateURL* const default_engine = GetDefaultEngine(profile);
  if (has_text_ && default_engine) {
    methods_.push_back({Method::Kind::kText});
  }

  const auto add_note = [this](const std::u16string& text) {
    auto* const note = AddChildView(std::make_unique<views::Label>(
        text, views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
    note->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    note->SetMultiLine(true);
    note->SetBackgroundColor(kColorOmniboxResultsBackground);
    note->SetEnabledColor(kColorOmniboxResultsTextDimmed);
    note->SetBorder(views::CreateEmptyBorder(kNotePadding));
  };
  if (default_engine && default_engine->image_url().empty()) {
    add_note(l10n_util::GetStringFUTF16(IDS_MUNKIN_SEARCH_PICTURE_UNSUPPORTED,
                                        default_engine->short_name()));
  }
  const ui::ImageModel chat = ui::ImageModel::FromVectorIcon(
      vector_icons::kChatIcon, kColorOmniboxResultsIcon);
  for (size_t i = 0; i < methods_.size(); ++i) {
    ui::ImageModel icon;
    std::u16string title;
    std::u16string detail;
    std::u16string key;
    switch (methods_[i].kind) {
      case Method::Kind::kEngine: {
        const PictureEngine& engine = engines_[methods_[i].engine];
        icon = engine.icon;
        title = engine.engine->short_name();
        if (has_text_) {
          detail = l10n_util::GetStringUTF16(
              engine.is_google ? IDS_MUNKIN_SEARCH_PICTURE_AND_TEXT
                               : IDS_MUNKIN_SEARCH_PICTURE_ONLY);
        }
        break;
      }
      case Method::Kind::kAi:
        icon = chat;
        title = l10n_util::GetStringFUTF16(
            IDS_MUNKIN_AI_ASK, base::ASCIIToUTF16(GetProgramName(*program)));
        detail = l10n_util::GetStringUTF16(IDS_MUNKIN_SEARCH_PICTURE_AI);
        key = l10n_util::GetStringUTF16(IDS_MUNKIN_AI_ASK_KEY);
        break;
      case Method::Kind::kText:
        icon = GetEngineIcon(*default_engine);
        title = l10n_util::GetStringFUTF16(IDS_MUNKIN_SEARCH_PICTURE_TEXT_ONLY,
                                           default_engine->short_name());
        break;
    }
    rows_.push_back(AddChildView(std::make_unique<ActionRow>(
        icon, title, detail, key,
        base::BindRepeating(&PictureMethods::Choose, base::Unretained(this),
                            i))));
    rows_.back()->GetViewAccessibility().SetRole(
        ax::mojom::Role::kListBoxOption);
  }
  add_note(l10n_util::GetStringUTF16(IDS_MUNKIN_SEARCH_PICTURE_PRIVACY));

  // The one that only needs a text is the last one.
  if (selected_ >= rows_.size()) {
    selected_ = 0;
  }
  if (!rows_.empty()) {
    rows_[selected_]->SetSelected(true);
  }
}

void PictureMethods::Choose(size_t index) {
  PrefService* const prefs = browser_->GetProfile()->GetPrefs();
  const Method method = methods_[index];
  // Nothing after these, because the search may be gone.
  switch (method.kind) {
    case Method::Kind::kEngine:
      prefs->SetString(kPictureMethodPref, engines_[method.engine].id);
      delegate_->SearchPicture(engines_[method.engine]);
      break;
    case Method::Kind::kAi:
      prefs->SetString(kPictureMethodPref, kAiId);
      delegate_->AskAboutPicture();
      break;
    case Method::Kind::kText:
      delegate_->SearchText();
      break;
  }
}

BEGIN_METADATA(PictureMethods)
END_METADATA

}  // namespace munkin
