// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATE_PREFS_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATE_PREFS_H_

namespace munkin {

// The program, the model and the effort that translate. They aren't the ones
// that answer questions, because here a fast model is better.
inline constexpr char kTranslateChoicePref[] = "munkin.translate.choice";

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATE_PREFS_H_
