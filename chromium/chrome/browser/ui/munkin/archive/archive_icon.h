// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_ICON_H_
#define CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_ICON_H_

#include "ui/base/models/image_model.h"

namespace munkin {

struct ArchivedItem;

// Returns the image to show next to the name of `item`.
ui::ImageModel GetArchivedItemIcon(const ArchivedItem& item);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_ICON_H_
