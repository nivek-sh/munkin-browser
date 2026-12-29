// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATION_CARD_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATION_CARD_H_

#include <string>

namespace content {
class WebContents;
}  // namespace content

namespace gfx {
class Rect;
}  // namespace gfx

namespace munkin {

// Shows a card next to the selected `text` with its translation. It's made on
// the device, and with the AI only if the person asks. `selection` is where the
// text is in the page, that can replace it if it `is_editable`.
void ShowTranslationCard(content::WebContents* contents,
                         const std::u16string& text,
                         const gfx::Rect& selection,
                         bool is_editable);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATION_CARD_H_
