// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_DIALOGS_ERROR_DIALOG_H_
#define CHROME_BROWSER_UI_MUNKIN_DIALOGS_ERROR_DIALOG_H_

class BrowserWindowInterface;

namespace munkin {

// Says that something has failed, with the string whose id is `message`.
void ShowErrorDialog(BrowserWindowInterface* browser, int message);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_DIALOGS_ERROR_DIALOG_H_
