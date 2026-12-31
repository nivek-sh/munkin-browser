// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_

#include <string>

namespace munkin {

class Agent;
struct AgentLogEntry;

// What a step is, like "Typed in “Subject”".
std::u16string DescribeStep(const AgentLogEntry& step);
// What has come out of it, like how much it has typed, or empty.
std::u16string GetStepResult(const AgentLogEntry& step);
// Its site and its result, or only one of them, or empty.
std::u16string GetStepDetail(const AgentLogEntry& step);
// Why it hasn't worked, or empty if it has.
std::u16string GetStepError(const AgentLogEntry& step);

// What the person calls the program of `agent`.
std::u16string GetAgentName(Agent& agent);
// What it's doing now, or the last thing that it has done.
std::u16string DescribeNow(Agent& agent);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_
