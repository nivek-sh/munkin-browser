// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_COMMANDS_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_COMMANDS_H_

namespace munkin {

// Commands for the page that's being used in a strip. The shortcuts people
// choose are saved by these numbers, so they can't change. They're in a range
// that chrome_command_ids.h doesn't use.
inline constexpr int kPreviousStripPageCommand = 34590;
inline constexpr int kNextStripPageCommand = 34591;
inline constexpr int kMoveStripPageBackCommand = 34592;
inline constexpr int kMoveStripPageForwardCommand = 34593;
inline constexpr int kWholeStripPageCommand = 34594;
inline constexpr int kHalfStripPageCommand = 34595;

inline constexpr int kStripCommands[] = {
    kPreviousStripPageCommand, kNextStripPageCommand,
    kMoveStripPageBackCommand, kMoveStripPageForwardCommand,
    kWholeStripPageCommand,    kHalfStripPageCommand,
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_COMMANDS_H_
