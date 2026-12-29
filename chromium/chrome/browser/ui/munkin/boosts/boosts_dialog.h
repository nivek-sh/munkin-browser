// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOSTS_DIALOG_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOSTS_DIALOG_H_

#include <string>

class BrowserWindowInterface;

namespace munkin {

struct Boost;

// Shows all the boosts, to turn them off, delete them, or take them from files.
void ShowBoostsDialog(BrowserWindowInterface* browser);

// Asks for a file, and saves the boost of `site` there.
void ExportBoost(BrowserWindowInterface* browser,
                 const std::string& site,
                 const Boost& boost);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOSTS_DIALOG_H_
