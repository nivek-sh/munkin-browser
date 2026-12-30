// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_STRINGS_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_STRINGS_H_

class Profile;

namespace content {
class WebUIDataSource;
}  // namespace content

namespace munkin {

// Adds what the page of the settings about agents needs from the beginning.
void AddAgentsStrings(content::WebUIDataSource* source, Profile* profile);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_STRINGS_H_
