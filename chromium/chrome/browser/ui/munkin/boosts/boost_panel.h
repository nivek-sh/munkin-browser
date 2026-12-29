// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_PANEL_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_PANEL_H_

class BrowserWindowInterface;

namespace views {
class View;
class Widget;
}  // namespace views

namespace munkin {

// Opens the panel to change the boost of the site of the active tab, below
// `anchor`. It floats over the page, and can be moved. Returns null if the page
// can't have one.
views::Widget* ShowBoostPanel(BrowserWindowInterface* browser,
                              views::View* anchor);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_PANEL_H_
