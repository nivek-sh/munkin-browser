// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_STEPS_VIEW_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_STEPS_VIEW_H_

#include <map>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/layout/box_layout_view.h"

namespace views {
class Label;
}

namespace munkin {

class AgentSteps;

// The list of what an agent has done, the last thing first.
class StepsView : public views::BoxLayoutView {
  METADATA_HEADER(StepsView, views::BoxLayoutView)

 public:
  // `chosen` runs with the id of the step that the person presses.
  StepsView(base::RepeatingCallback<void(int)> chosen,
            base::RepeatingClosure dock,
            base::RepeatingClosure close);
  StepsView(const StepsView&) = delete;
  StepsView& operator=(const StepsView&) = delete;
  ~StepsView() override;

  // Shows `steps`, which can be the ones of another agent if the list is empty.
  void Update(const AgentSteps& steps);
  void Clear();

  // Whether it's at the side of the page, instead of over it, and whether the
  // person uses the page, where it can't be anywhere else.
  void SetDocked(bool is_docked, bool is_in_control);

 private:
  class Row;

  void OnPressed(int step);
  void Choose(int step);

  const base::RepeatingCallback<void(int)> chosen_;
  raw_ptr<views::ToggleImageButton> dock_button_;
  raw_ptr<views::Label> help_;
  raw_ptr<views::View> close_button_;
  raw_ptr<views::BoxLayoutView> list_;
  // By the id of their step.
  std::map<int, raw_ptr<Row>> rows_;
  // The one that shows its details, or 0.
  int open_step_ = 0;
  base::WeakPtrFactory<StepsView> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_STEPS_VIEW_H_
