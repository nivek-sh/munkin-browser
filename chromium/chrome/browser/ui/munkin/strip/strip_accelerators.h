// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_ACCELERATORS_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_ACCELERATORS_H_

#include "build/build_config.h"
// The target of accelerator_table.cc, which this is for, depends on this one.
#include "chrome/browser/ui/accelerator_table.h"  // nogncheck
#include "chrome/browser/ui/munkin/strip/strip_commands.h"
#include "ui/events/event_constants.h"
#include "ui/events/keycodes/keyboard_codes.h"

namespace munkin {

#if !BUILDFLAG(IS_MAC)
inline constexpr AcceleratorMapping kStripAccelerators[] = {
    {ui::VKEY_LEFT, ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN,
     kPreviousStripPageCommand},
    {ui::VKEY_RIGHT, ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN,
     kNextStripPageCommand},
    {ui::VKEY_LEFT, ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN | ui::EF_SHIFT_DOWN,
     kMoveStripPageBackCommand},
    {ui::VKEY_RIGHT, ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN | ui::EF_SHIFT_DOWN,
     kMoveStripPageForwardCommand},
    {ui::VKEY_UP, ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN,
     kWholeStripPageCommand},
    {ui::VKEY_DOWN, ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN,
     kHalfStripPageCommand},
};
#endif  // !BUILDFLAG(IS_MAC)

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_ACCELERATORS_H_
