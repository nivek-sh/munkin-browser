// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "base/functional/callback_forward.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia.h"

namespace munkin {

// A picture to search with. It's only in the computer until it's sent.
struct Picture {
  Picture();
  Picture(Picture&&);
  Picture& operator=(Picture&&);
  ~Picture();

  // A JPEG no bigger than what the search engines and the AI look at.
  std::vector<uint8_t> jpeg;
  gfx::Size size;
  // A small copy, to show it.
  std::vector<uint8_t> thumbnail_jpeg;
  gfx::ImageSkia thumbnail;
};

// What there was to paste.
enum class PasteKind {
  kPicture,
  // Something that isn't a picture, or that has a text too, as the cells of a
  // spreadsheet do.
  kOther,
  // It looked like a picture but it can't be read.
  kBroken,
};

// Reads the picture of the clipboard, that can also be a file copied in the
// file explorer. `callback` gets it only if the first argument is kPicture.
void ReadPictureToPaste(
    base::OnceCallback<void(PasteKind, std::optional<Picture>)> callback);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_H_
