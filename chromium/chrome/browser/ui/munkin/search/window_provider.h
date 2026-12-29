// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_WINDOW_PROVIDER_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_WINDOW_PROVIDER_H_

#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "components/omnibox/browser/autocomplete_provider.h"

class BrowserWindowInterface;
class OmniboxAction;

namespace munkin {

// Suggests what the browser itself has: the open tabs of any space, the spaces
// and the actions.
class WindowProvider : public AutocompleteProvider {
 public:
  // `on_chosen` runs when one of them is chosen.
  WindowProvider(BrowserWindowInterface* browser,
                 base::RepeatingClosure on_chosen);

  // AutocompleteProvider:
  void Start(const AutocompleteInput& input, bool minimal_changes) override;

 private:
  ~WindowProvider() override;

  using Words = std::vector<std::u16string>;
  void AddTabs(const Words& words);
  void AddArchived(const Words& words);
  void AddSpaces(const Words& words);
  void AddCommands(const Words& words);
  AutocompleteMatch CreateMatch(omnibox::AutocompleteMatchType type,
                                int relevance,
                                const std::u16string& title,
                                const std::u16string& detail,
                                scoped_refptr<OmniboxAction> action);

  const raw_ref<BrowserWindowInterface> browser_;
  const base::RepeatingClosure on_chosen_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_WINDOW_PROVIDER_H_
