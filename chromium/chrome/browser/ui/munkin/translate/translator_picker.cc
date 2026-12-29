// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/translate/translator_picker.h"

#include <algorithm>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/translate/ai_translator.h"
#include "chrome/grit/generated_resources.h"
#include "components/constrained_window/constrained_window_views.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/models/simple_combobox_model.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_model_host.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/controls/label.h"

namespace munkin {

namespace {

constexpr int kSpacing = 8;

void SetItems(views::Combobox* list,
              const std::vector<std::u16string>& names,
              size_t selected) {
  std::vector<ui::SimpleComboboxModel::Item> items;
  for (const std::u16string& name : names) {
    items.emplace_back(name);
  }
  list->SetOwnedModel(
      std::make_unique<ui::SimpleComboboxModel>(std::move(items)));
  list->SetSelectedIndex(selected);
}

}  // namespace

views::Combobox* AddListRow(views::View* parent,
                            const std::u16string& name,
                            std::unique_ptr<views::Combobox> list) {
  auto* const row =
      parent->AddChildView(std::make_unique<views::BoxLayoutView>());
  row->SetBetweenChildSpacing(kSpacing);
  row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
  auto* const label = row->AddChildView(std::make_unique<views::Label>(name));
  label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  row->SetFlexForView(label, 1);
  list->GetViewAccessibility().SetName(name);
  // The names of some models are long, and the row is as wide as the rest.
  list->SetSizeToLargestLabel(false);
  return row->AddChildView(std::move(list));
}

TranslatorPicker::TranslatorPicker(AiTranslator& translator,
                                   base::RepeatingClosure on_changed)
    : translator_(translator),
      on_changed_(std::move(on_changed)),
      programs_(translator.ai().GetPrograms()) {
  SetOrientation(views::BoxLayout::Orientation::kVertical);
  SetBetweenChildSpacing(kSpacing);
  SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
  const auto add = [this](int name, void (TranslatorPicker::*chosen)()) {
    views::Combobox* const list =
        AddListRow(this, l10n_util::GetStringUTF16(name),
                   std::make_unique<views::Combobox>());
    list->SetCallback(base::BindRepeating(chosen, base::Unretained(this)));
    return list;
  };
  program_ = add(IDS_MUNKIN_AI_PROGRAM, &TranslatorPicker::OnProgramChosen);
  model_ = add(IDS_MUNKIN_AI_MODEL, &TranslatorPicker::OnModelChosen);
  effort_ = add(IDS_MUNKIN_AI_EFFORT, &TranslatorPicker::OnEffortChosen);

  std::vector<std::u16string> names;
  for (const AgentProgram program : programs_) {
    names.push_back(base::UTF8ToUTF16(GetProgramName(program)));
  }
  const auto current =
      std::ranges::find(programs_, translator.GetChoice().program);
  if (current != programs_.end()) {
    SetItems(program_, names, current - programs_.begin());
  }
  LoadModels();
}

TranslatorPicker::~TranslatorPicker() = default;

void TranslatorPicker::OnProgramChosen() {
  Save({.program = programs_[*program_->GetSelectedIndex()]});
  LoadModels();
}

void TranslatorPicker::OnModelChosen() {
  const size_t index = *model_->GetSelectedIndex();
  // The first one is the one that the program uses on its own.
  Save({.program = translator_->GetChoice().program,
        .model = index ? models_[index - 1].id : std::string()});
  // Some programs only tell the efforts of a model after choosing it.
  LoadModels();
}

void TranslatorPicker::OnEffortChosen() {
  AgentChoice choice = translator_->GetChoice();
  const size_t index = *effort_->GetSelectedIndex();
  choice.effort = index ? efforts_[index - 1] : std::string();
  Save(choice);
}

void TranslatorPicker::Save(const AgentChoice& choice) {
  translator_->SetChoice(choice);
  on_changed_.Run();
}

void TranslatorPicker::LoadModels() {
  SetItems(model_, {l10n_util::GetStringUTF16(IDS_MUNKIN_AI_LOADING_MODELS)},
           0);
  model_->SetEnabled(false);
  effort_->parent()->SetVisible(false);
  const AgentChoice choice = translator_->GetChoice();
  translator_->ai().GetModels(
      choice, base::BindOnce(&TranslatorPicker::OnModels,
                             weak_factory_.GetWeakPtr(), choice.program));
}

void TranslatorPicker::OnModels(AgentProgram program,
                                const std::vector<AgentModel>& models) {
  if (program != translator_->GetChoice().program) {
    return;
  }
  models_ = models;
  std::erase_if(models_,
                [](const AgentModel& model) { return model.id.empty(); });
  // It's used even if the program doesn't list it.
  const std::string chosen = translator_->GetChoice().model;
  if (!chosen.empty() &&
      !std::ranges::contains(models_, chosen, &AgentModel::id)) {
    AgentModel& model = models_.emplace_back();
    model.id = chosen;
    model.name = chosen;
  }
  ShowModels();
  ShowEfforts();
}

void TranslatorPicker::ShowModels() {
  const AgentChoice choice = translator_->GetChoice();
  std::vector<std::u16string> names = {
      l10n_util::GetStringUTF16(IDS_MUNKIN_AI_DEFAULT_MODEL)};
  size_t selected = 0;
  for (const AgentModel& model : models_) {
    if (model.id == choice.model) {
      selected = names.size();
    }
    names.push_back(base::UTF8ToUTF16(model.name));
  }
  SetItems(model_, names, selected);
  model_->SetEnabled(true);
}

void TranslatorPicker::ShowEfforts() {
  const AgentChoice choice = translator_->GetChoice();
  const auto model =
      std::ranges::find(models_, choice.model, &AgentModel::id);
  efforts_ = model != models_.end() ? model->efforts
                                    : std::vector<std::string>();
  std::vector<std::u16string> names = {
      l10n_util::GetStringUTF16(IDS_MUNKIN_AI_EFFORT_DEFAULT)};
  size_t selected = 0;
  for (const std::string& effort : efforts_) {
    if (effort == choice.effort) {
      selected = names.size();
    }
    names.push_back(DescribeEffort(effort));
  }
  SetItems(effort_, names, selected);
  effort_->parent()->SetVisible(!efforts_.empty());
  PreferredSizeChanged();
}

BEGIN_METADATA(TranslatorPicker)
END_METADATA

void ShowTranslatorDialog(BrowserWindowInterface* browser) {
  AiTranslator* const translator =
      AiTranslatorFactory::GetForProfile(browser->GetProfile());
  if (!translator || !translator->IsAvailable()) {
    return;
  }
  constrained_window::ShowBrowserModal(
      ui::DialogModel::Builder()
          .SetTitle(l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_AI_SETTING))
          .AddCustomField(
              std::make_unique<views::BubbleDialogModelHost::CustomView>(
                  std::make_unique<TranslatorPicker>(*translator,
                                                     base::DoNothing()),
                  views::BubbleDialogModelHost::FieldType::kControl))
          .AddOkButton(base::DoNothing(),
                       ui::DialogModel::Button::Params().SetLabel(
                           l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_DONE)))
          .Build(),
      browser->GetWindow()->GetNativeWindow());
}

}  // namespace munkin
