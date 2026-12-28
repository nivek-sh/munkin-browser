// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_SPACES_ICON_PICKER_H_
#define CHROME_BROWSER_UI_PUNKU_SPACES_ICON_PICKER_H_

#include <optional>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "chrome/browser/ui/punku/spaces/space_icons.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

namespace punku {

// The icons of the spaces and the folders, to choose one.
class IconPicker : public views::View {
  METADATA_HEADER(IconPicker, views::View)

 public:
  static constexpr int kDefaultColumns = 8;

  using SelectedCallback = base::RepeatingCallback<void(std::string_view)>;

  // `selected` is the id of one, or an empty string for none. It runs
  // `callback` each time that one is chosen. `first` goes before the rest.
  IconPicker(std::string_view selected,
             SelectedCallback callback,
             int columns = kDefaultColumns,
             std::optional<SpaceIcon> first = std::nullopt);
  ~IconPicker() override;

  // views::View:
  views::View* GetSelectedViewForGroup(int group) override;

 private:
  class IconButton;

  void Select(std::string_view id);
  void OnPressed(std::string_view id);

  const SelectedCallback callback_;
  std::vector<raw_ptr<IconButton>> buttons_;
};

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_SPACES_ICON_PICKER_H_
