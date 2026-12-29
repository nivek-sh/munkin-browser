// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/archive_icon.h"

#include "chrome/browser/favicon/favicon_utils.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/archive/archive_store.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/gfx/favicon_size.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"

namespace munkin {

ui::ImageModel GetArchivedItemIcon(const ArchivedItem& item) {
  if (item.type == ArchivedItem::Type::kGroup) {
    return ui::ImageModel::FromVectorIcon(
        vector_icons::kFolderFlippableIcon,
        kColorNewTabButtonCRForegroundFrameActive, gfx::kFaviconSize);
  }
  return item.icon.isNull()
             ? favicon::GetDefaultFaviconModel(kColorBookmarkBarBackground)
             : ui::ImageModel::FromImageSkia(
                   gfx::ImageSkia(gfx::ImageSkiaRep(item.icon, 2.0f)));
}

}  // namespace munkin
