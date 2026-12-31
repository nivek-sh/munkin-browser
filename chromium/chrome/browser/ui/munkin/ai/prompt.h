// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_PROMPT_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_PROMPT_H_

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "url/gurl.h"

namespace munkin {

// A page that someone shares with the AI.
struct SharedPage {
  // What the AI calls the tab.
  int tab = 0;
  std::string title;
  std::string url;
  std::string text;
  bool is_cut = false;
  // The AI has the same text from before, so it isn't sent again.
  bool was_sent = false;
};

struct ListedTab {
  int tab = 0;
  std::string title;
  std::string url;
};

struct PromptMessage {
  bool is_answer = false;
  std::string text;
};

struct Prompt {
  Prompt();
  Prompt(const Prompt&);
  Prompt(Prompt&&);
  Prompt& operator=(const Prompt&);
  Prompt& operator=(Prompt&&);
  ~Prompt();

  // What has been said before, if the program doesn't know it.
  std::vector<PromptMessage> history;
  std::vector<SharedPage> pages;
  std::string selection;
  // The tab that the person gives it to work there, or empty.
  std::string given_title;
  std::string given_url;
  // The tabs of the space, and the names of the spaces.
  std::vector<ListedTab> tabs;
  std::vector<std::string> spaces;
  std::string question;
};

// What the AI has to know before the first question.
std::string GetAiInstructions();
// The same if it can use the browser. Its tools come with their own.
std::string GetTaskInstructions();

// Returns what to send to the program. `mark` is something that the pages can't
// guess, so that they can't pretend to be anything else.
std::string BuildPrompt(const Prompt& prompt, std::string_view mark);

// An answer, without the block with what the AI proposes to do.
struct SplitAnswer {
  std::string text;
  std::optional<std::string> block;
};
// While it arrives, the beginning of the block isn't in the text either.
SplitAnswer SplitProposal(std::string_view answer, bool is_complete);

// Something that the AI proposes to do.
struct ProposedAction {
  enum class Type { kGroup, kMove, kArchive, kClose, kOpen, kBookmark };

  ProposedAction();
  ProposedAction(const ProposedAction&);
  ProposedAction(ProposedAction&&);
  ProposedAction& operator=(const ProposedAction&);
  ProposedAction& operator=(ProposedAction&&);
  ~ProposedAction();

  Type type = Type::kOpen;
  std::vector<int> tabs;
  // The one of the group or the folder.
  std::string name;
  // The position of the space in Prompt::spaces.
  size_t space = 0;
  std::vector<GURL> urls;
};

struct Proposal {
  Proposal();
  Proposal(const Proposal&);
  Proposal(Proposal&&);
  Proposal& operator=(const Proposal&);
  Proposal& operator=(Proposal&&);
  ~Proposal();

  std::string title;
  std::vector<ProposedAction> actions;
  // It needs the list of tabs before it can propose anything.
  bool needs_tabs = false;
};

// Reads a block from SplitProposal(). It leaves out what isn't about
// `known_tabs`, the ones that someone has shared, or about one of the
// `space_count` spaces. There's no value if there's nothing left.
std::optional<Proposal> ParseProposal(std::string_view block,
                                      const std::set<int>& known_tabs,
                                      size_t space_count);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_PROMPT_H_
