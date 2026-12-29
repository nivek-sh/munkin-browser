// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_SEARCH_RESULTS_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_SEARCH_RESULTS_H_

#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_popup_view.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

class OmniboxController;

namespace munkin {

class SearchResultRow;

// The list of suggestions under the text field. The model of the text field has
// the suggestions and which one is selected.
class SearchResults : public views::View,
                      public OmniboxPopupView,
                      public OmniboxEditModel::Observer {
  METADATA_HEADER(SearchResults, views::View)

 public:
  // `on_resized` runs when the number of suggestions changes.
  SearchResults(OmniboxController* controller,
                base::RepeatingClosure on_resized);
  SearchResults(const SearchResults&) = delete;
  SearchResults& operator=(const SearchResults&) = delete;
  ~SearchResults() override;

  // OmniboxPopupView:
  bool IsOpen() const override;
  void InvalidateLine(size_t line) override;
  void UpdatePopupAppearance() override;
  void ProvideButtonFocusHint(size_t line) override;
  void OnDragCanceled() override {}
  void GetPopupAccessibleNodeData(ui::AXNodeData* node_data) const override;
  bool IsSelectionPopupControlled() const override;

  // OmniboxEditModel::Observer:
  void OnSelectionChanged(OmniboxPopupSelection old_selection,
                          OmniboxPopupSelection new_selection) override;
  void OnMatchIconUpdated(size_t index) override;
  void OnContentsChanged() override;
  void OnCharTyped(base::TimeTicks timestamp) override {}

 private:
  void UpdateRow(size_t line);

  const base::RepeatingClosure on_resized_;
  std::vector<raw_ptr<SearchResultRow>> rows_;
  size_t visible_rows_ = 0;
  base::ScopedObservation<OmniboxEditModel, OmniboxEditModel::Observer>
      model_observation_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_SEARCH_RESULTS_H_
