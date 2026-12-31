// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_HISTORY_PREFS_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_HISTORY_PREFS_H_

namespace munkin {

// What the dialog to delete the browsing data has marked, as in
// components/browsing_data/core/pref_names.h.
inline constexpr char kDeleteAgentHistoryPref[] =
    "browser.clear_data.munkin_agents";
inline constexpr char kDeleteAgentHistoryOnExitPref[] =
    "browser.clear_data.munkin_agents_on_exit";

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_HISTORY_PREFS_H_
