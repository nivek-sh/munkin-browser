// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/values.h"

namespace munkin {

class Agent;
enum class NoTab;
struct AgentLogEntry;

// What a step is, like "Typed in “Subject”".
std::u16string DescribeStep(const AgentLogEntry& step);
// What has come out of it, like how much it has typed, or empty.
std::u16string GetStepResult(const AgentLogEntry& step);
// Its site and its result, or only one of them, or empty.
std::u16string GetStepDetail(const AgentLogEntry& step);
// Why it hasn't worked, or empty if it has.
std::u16string GetStepError(const AgentLogEntry& step);

// What has to stand out of it: "question", "failure", "file" or nothing.
std::string_view GetStepKind(const AgentLogEntry& step);
// All of that for a page.
base::DictValue DescribeStepForPage(const AgentLogEntry& step);
// The ones to show. What waited for an answer that came later is there again,
// after the question.
std::vector<const AgentLogEntry*> GetStepsToShow(
    base::span<const AgentLogEntry> entries);

// Returns how many there are with the plural `message`, or empty if there are
// none.
std::u16string DescribeCount(int message, int count);
// Puts the ones that aren't empty in a line.
std::u16string JoinDetails(std::vector<std::u16string> details);
// Puts some of the names in a sentence, when there are too many of them.
std::u16string JoinNames(std::vector<std::u16string> names);

// Why the program that the person calls `name` can't have a tab of them.
std::u16string DescribeNoTab(NoTab reason, const std::u16string& name);

// What the person calls the program of `agent`.
std::u16string GetAgentName(Agent& agent);
// What it's doing now, or the last thing that it has done.
std::u16string DescribeNow(Agent& agent);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_STEP_TEXT_H_
