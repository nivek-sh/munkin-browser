// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_LIST_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_LIST_H_

#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout_view.h"

namespace views {
class Textfield;
}  // namespace views

namespace munkin {

// The sites that always open in a space, in its editor, to remove them and add
// others.
class SiteList : public views::BoxLayoutView,
                 public views::TextfieldController {
  METADATA_HEADER(SiteList, views::BoxLayoutView)

 public:
  explicit SiteList(const std::vector<std::string>& sites);
  SiteList(const SiteList&) = delete;
  SiteList& operator=(const SiteList&) = delete;
  ~SiteList() override;

  // Adds what is still in the text field, if it's a site, and returns them.
  const std::vector<std::string>& Finish();

  views::Textfield* field() { return field_; }

 private:
  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override;
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override;

  void AddTyped();
  void Remove(const std::string& site);
  void UpdateRows();

  std::vector<std::string> sites_;
  raw_ptr<views::View> rows_ = nullptr;
  raw_ptr<views::Textfield> field_ = nullptr;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_LIST_H_
