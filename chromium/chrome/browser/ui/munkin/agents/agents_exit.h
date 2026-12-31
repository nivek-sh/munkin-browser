// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_EXIT_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_EXIT_H_

#include "base/functional/callback_forward.h"

class BrowserWindowInterface;

namespace munkin {

// As AgentsPresence::CanClose(), for the profile of `browser`.
bool CanCloseWithAgents(BrowserWindowInterface* browser,
                        base::OnceCallback<void(bool can_close)> callback);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_EXIT_H_
