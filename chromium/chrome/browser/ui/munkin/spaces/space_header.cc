// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/space_header.h"

#include <utility>

#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/views/view_utils.h"

namespace munkin {

SpaceHeader::SpaceHeader(ShowMenuCallback show_menu)
    : SectionHeader(l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_OPTIONS),
                    std::move(show_menu)) {}

SpaceHeader::~SpaceHeader() = default;

// static
SpaceHeader* SpaceHeader::FindIn(const views::View* tab_strip) {
  for (views::View* child : tab_strip->children()) {
    if (auto* const header = views::AsViewClass<SpaceHeader>(child)) {
      return header;
    }
  }
  return nullptr;
}

BEGIN_METADATA(SpaceHeader)
END_METADATA

}  // namespace munkin
