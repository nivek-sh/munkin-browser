// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_REVIEW_PROMPT_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_REVIEW_PROMPT_H_

#include <string>
#include <string_view>
#include <vector>

namespace munkin {

// Something that an agent wants to do, for an AI to say whether the person has
// to see it first.
struct ReviewRequest {
  ReviewRequest();
  ReviewRequest(const ReviewRequest&);
  ReviewRequest(ReviewRequest&&);
  ReviewRequest& operator=(const ReviewRequest&);
  ReviewRequest& operator=(ReviewRequest&&);
  ~ReviewRequest();

  // In English, and only what the browser knows.
  std::string action;
  // What the page calls what it's on, or what it says. It can be empty, as all
  // of the rest.
  std::string name;
  std::string file;
  std::string site;
  // What the agent says that it's for.
  std::string reason;
  // The last things that the person has asked for, the oldest first. They are
  // only known for the agents that Munkin runs.
  std::vector<std::string> requests;
  // What the agent has done before, the oldest first.
  std::vector<std::string> steps;
};

// What the AI has to know before it.
std::string GetReviewInstructions();

// Returns what to send. `mark` is something that the pages can't guess, so that
// they can't pretend to be anything else.
std::string BuildReviewPrompt(const ReviewRequest& request,
                              std::string_view mark);

// Whether `answer` is a clear yes.
bool IsReviewAllowed(std::string_view answer);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_REVIEW_PROMPT_H_
