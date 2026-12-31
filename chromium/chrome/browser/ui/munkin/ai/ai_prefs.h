// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_PREFS_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_PREFS_H_

namespace munkin {

// Whether the AI can be used, if there's some program for it.
inline constexpr char kAiPref[] = "munkin.ai.enabled";
// The program, the model and the effort of the new conversations.
inline constexpr char kAiChoicePref[] = "munkin.ai.choice";
// Whether the person has let the AI use the browser from the column, and the
// profile and the choice of each space.
inline constexpr char kAiAgentModePref[] = "munkin.ai.agent_mode";
// The models that each program told the last time.
inline constexpr char kAiModelsPref[] = "munkin.ai.models";
// The conversations that some programs still have to delete, by their ids.
inline constexpr char kAiLeftoversPref[] = "munkin.ai.leftovers";
inline constexpr char kAiColumnWidthPref[] = "munkin.ai.column_width";

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_PREFS_H_
