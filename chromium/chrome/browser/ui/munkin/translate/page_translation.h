// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_PAGE_TRANSLATION_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_PAGE_TRANSLATION_H_

#include <memory>

#include "base/functional/callback_forward.h"

namespace content {
class WebContents;
}  // namespace content

namespace views {
class View;
}  // namespace views

namespace munkin {

// Returns what the bubble that translates the page of `contents` has to do it
// with the AI, or null if there's none. `translate` has to translate the page,
// as if someone had chosen the language.
std::unique_ptr<views::View> CreateAiRow(content::WebContents* contents,
                                         base::RepeatingClosure translate);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_PAGE_TRANSLATION_H_
