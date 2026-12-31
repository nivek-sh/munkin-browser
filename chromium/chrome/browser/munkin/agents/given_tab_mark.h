// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_GIVEN_TAB_MARK_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_GIVEN_TAB_MARK_H_

#include <string>

namespace content {
class WebContents;
}  // namespace content

namespace munkin {

// The host of the page that is in a tab while an agent has what was there, and
// the parameter with the address of the tab.
inline constexpr char kGivenTabHost[] = "munkin-given";
inline constexpr char kGivenTabUrlParameter[] = "url";

// Marks `contents` as the ones that are in a tab while `holder` has what was
// there.
void MarkAsGivenTab(content::WebContents* contents,
                    const std::u16string& holder);

// Returns who has what was in the tab of `contents`, or an empty string if it
// has it. `contents` can be null.
std::u16string GetGivenTabHolder(content::WebContents* contents);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_GIVEN_TAB_MARK_H_
