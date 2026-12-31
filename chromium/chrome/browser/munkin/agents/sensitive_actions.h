// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_SENSITIVE_ACTIONS_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_SENSITIVE_ACTIONS_H_

#include <string_view>

class GURL;

namespace munkin {

class PageTree;
struct PageElement;

// What tells the actions that the person has to allow from the rest. It's only
// a guess: a page can call them anything. The limit that holds is the one of
// the sites.

// Whether `name`, which is what a button says, is about buying, paying,
// sending, publishing or deleting.
bool SoundsSensitive(std::string_view name);

// Whether `text`, of a button or of what a page asks, may be about buying,
// paying or moving money.
bool SoundsLikeMoney(std::string_view text);

// Whether clicking `element`, which is in `tree`, may do one of those things.
bool IsSensitiveToClick(const PageTree& tree, const PageElement& element);

// Whether pressing Enter in `element` may, because of the form that it's in.
bool IsSensitiveToSubmit(const PageTree& tree, const PageElement& element);

// Whether using `element`, or what the page has if it's null, may cost money.
bool IsAboutMoney(const PageTree& tree, const PageElement* element);

// Whether a frame at `url` is there to check that there's a person. Agents
// never use them.
bool IsCaptcha(const GURL& url);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_SENSITIVE_ACTIONS_H_
