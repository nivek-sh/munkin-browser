// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_AI_AI_PREFS_H_
#define CHROME_BROWSER_UI_PUNKU_AI_AI_PREFS_H_

namespace punku {

// Whether the AI can be used, if there's some program for it.
inline constexpr char kAiPref[] = "punku.ai.enabled";
// The program, the model and the effort of the new conversations.
inline constexpr char kAiChoicePref[] = "punku.ai.choice";
// The conversations that some programs still have to delete, by their ids.
inline constexpr char kAiLeftoversPref[] = "punku.ai.leftovers";
inline constexpr char kAiColumnWidthPref[] = "punku.ai.column_width";

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_AI_AI_PREFS_H_
