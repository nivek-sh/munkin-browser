// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_SPACE_HEADER_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_SPACE_HEADER_H_

#include "chrome/browser/ui/munkin/section_header/section_header.h"
#include "ui/base/metadata/metadata_header_macros.h"

namespace munkin {

// The name of the active space, with a menu to change it. It's between the
// pinned tabs and the rest of them in the vertical tab strip.
class SpaceHeader : public SectionHeader {
  METADATA_HEADER(SpaceHeader, SectionHeader)

 public:
  explicit SpaceHeader(ShowMenuCallback show_menu);
  ~SpaceHeader() override;

  // Returns the one that `tab_strip` has, or null.
  static SpaceHeader* FindIn(const views::View* tab_strip);
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_SPACE_HEADER_H_
