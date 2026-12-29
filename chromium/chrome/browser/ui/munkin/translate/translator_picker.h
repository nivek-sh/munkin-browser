// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATOR_PICKER_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATOR_PICKER_H_

#include <memory>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/layout/box_layout_view.h"

class BrowserWindowInterface;

namespace views {
class Combobox;
}  // namespace views

namespace munkin {

class AiTranslator;

// Adds a list with a name at its left to `parent`, and returns the list.
views::Combobox* AddListRow(views::View* parent,
                            const std::u16string& name,
                            std::unique_ptr<views::Combobox> list);

// The lists to choose the program, the model and the reasoning that translate.
// What each program tells is what there is to choose.
class TranslatorPicker : public views::BoxLayoutView {
  METADATA_HEADER(TranslatorPicker, views::BoxLayoutView)

 public:
  // `on_changed` runs after each choice, that is saved already.
  TranslatorPicker(AiTranslator& translator, base::RepeatingClosure on_changed);
  TranslatorPicker(const TranslatorPicker&) = delete;
  TranslatorPicker& operator=(const TranslatorPicker&) = delete;
  ~TranslatorPicker() override;

 private:
  void OnProgramChosen();
  void OnModelChosen();
  void OnEffortChosen();
  void Save(const AgentChoice& choice);

  // Asks for the models, and shows them when they arrive.
  void LoadModels();
  void OnModels(AgentProgram program, const std::vector<AgentModel>& models);
  void ShowModels();
  void ShowEfforts();

  const raw_ref<AiTranslator> translator_;
  const base::RepeatingClosure on_changed_;
  const std::vector<AgentProgram> programs_;
  std::vector<AgentModel> models_;
  std::vector<std::string> efforts_;
  raw_ptr<views::Combobox> program_ = nullptr;
  raw_ptr<views::Combobox> model_ = nullptr;
  raw_ptr<views::Combobox> effort_ = nullptr;
  base::WeakPtrFactory<TranslatorPicker> weak_factory_{this};
};

// Shows the lists in a dialog, for the settings.
void ShowTranslatorDialog(BrowserWindowInterface* browser);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATOR_PICKER_H_
