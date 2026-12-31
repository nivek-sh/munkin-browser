// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_QUESTION_TEXT_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_QUESTION_TEXT_H_

#include <string>
#include <vector>

#include "chrome/common/munkin/agents.mojom-forward.h"

class Profile;

namespace munkin {

struct AgentQuestion;

// How a question is told to the person.
struct QuestionText {
  QuestionText();
  QuestionText(QuestionText&&);
  ~QuestionText();

  // The message with the id `sentence` and what it's about.
  int sentence = 0;
  std::vector<std::u16string> parts;
  // What the page asks, or empty.
  std::u16string quote;
  std::vector<std::u16string> warnings;
  // The file that comes or goes, or empty.
  std::u16string file;
  std::u16string file_details;
  // What the agent says that it's for, or empty.
  std::u16string reason;
};

QuestionText DescribeQuestion(Profile* profile, const AgentQuestion& question);

// The name of a program and of its agent profile, which ask the question.
std::u16string GetQuestionHeader(const std::string& program,
                                 const std::string& profile);

// The same for a program, which only shows plain text. `program` and
// `agent_profile` are names.
mojom::ProgramQuestionPtr GetQuestionForProgram(
    Profile* profile,
    const AgentQuestion& question,
    const std::string& program,
    const std::string& agent_profile);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_QUESTION_TEXT_H_
