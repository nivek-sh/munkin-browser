// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_ARCHIVE_USAGE_GAPS_H_
#define CHROME_BROWSER_UI_MUNKIN_ARCHIVE_USAGE_GAPS_H_

#include <vector>

#include "base/time/time.h"

namespace munkin {

// A time when nobody could use the browser, because it was closed or the
// computer was off.
struct UsageGap {
  base::Time start;
  base::Time end;
};

// Adds a gap to `gaps`, which are in order, if the browser was last seen
// running long before `now`, and forgets the oldest ones if there are too many.
// Nights are too short to be one. A null `last_seen` means that it never was.
void AddUsageGap(std::vector<UsageGap>& gaps,
                 base::Time last_seen,
                 base::Time now);

// Returns how long something that was last used at `last_used` has gone unused,
// without counting `gaps`. Nobody wants to come back from holidays and find
// that all their tabs are gone.
base::TimeDelta GetUnusedTime(const std::vector<UsageGap>& gaps,
                              base::Time last_used,
                              base::Time now);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_ARCHIVE_USAGE_GAPS_H_
