// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_HIDE_PART_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_HIDE_PART_H_

namespace base {
class Value;
}  // namespace base

namespace content {
class WebContents;
}  // namespace content

namespace gfx {
class Point;
}  // namespace gfx

class BrowserWindowInterface;

namespace munkin {

// Hides the part of the page of `contents` that is at `point`, in its view,
// from now on, and tells how to undo it.
void HidePartAt(content::WebContents* contents, const gfx::Point& point);

// Shows again the part that HidePartAt() has told about with `part`.
void ShowPartAgain(BrowserWindowInterface* browser, const base::Value& part);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_HIDE_PART_H_
