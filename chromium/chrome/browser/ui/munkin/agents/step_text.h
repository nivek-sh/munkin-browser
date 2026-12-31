// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_

#include <string>

namespace munkin {

class Agent;
struct AgentStep;

// What a step is, like "Typed in “Subject”".
std::u16string DescribeStep(const AgentStep& step);
// What else there's to know about it, or empty.
std::u16string GetStepDetail(const AgentStep& step);
// Why it hasn't worked, or empty if it has.
std::u16string GetStepError(const AgentStep& step);

// What the person calls the program of `agent`.
std::u16string GetAgentName(Agent& agent);
// What it's doing now, or the last thing that it has done.
std::u16string DescribeNow(Agent& agent);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_
