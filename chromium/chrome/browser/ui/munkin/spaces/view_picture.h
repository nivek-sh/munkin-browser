// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_VIEW_PICTURE_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_VIEW_PICTURE_H_

#include <memory>
#include <vector>

#include "ui/gfx/geometry/point.h"
#include "ui/gfx/image/image_skia.h"

namespace views {
class View;
}  // namespace views

namespace munkin {

// What a view and its children look like, in the pixels of the screen.
struct ViewPicture {
  gfx::ImageSkia image;
  gfx::Point origin;
};

// Takes a picture of the part of `view` that can be seen. It's placed as `view`
// is in `ancestor`.
ViewPicture TakePicture(views::View* view, const views::View* ancestor);

// Returns a view to put over that ancestor. It doesn't get any events.
std::unique_ptr<views::View> CreatePicturesView(
    std::vector<ViewPicture> pictures);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_VIEW_PICTURE_H_
