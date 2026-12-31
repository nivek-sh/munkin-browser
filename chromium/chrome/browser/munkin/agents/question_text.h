// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_QUESTION_TEXT_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_QUESTION_TEXT_H_

#include <string>
#include <vector>

#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/common/munkin/agents.mojom-forward.h"

class Profile;

namespace munkin {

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

// What the person can do with a question.
struct QuestionButton {
  enum class Action {
    kReply,
    // To choose the file that goes.
    kChooseFile,
    // To do what it asks in the page of the agent, or in a tab.
    kTakeControl,
    kOpenPage,
    // To leave it for later.
    kClose,
  };

  Action action = Action::kReply;
  // Only for kReply.
  AgentReply reply = AgentReply::kNo;
  std::u16string text;
  // Whether it stands out.
  bool is_main = false;
};

struct QuestionButtons {
  QuestionButtons();
  QuestionButtons(QuestionButtons&&);
  ~QuestionButtons();

  // The last one doesn't allow anything.
  std::vector<QuestionButton> buttons;
  // The ones that change the profile.
  std::vector<QuestionButton> lasting;
};

// `agent_profile` is the name of the one of the agent. `has_page` is whether
// the question is about a page of the agent that is open, and `is_own` whether
// it's one that Munkin runs.
QuestionButtons GetQuestionButtons(const AgentQuestion& question,
                                   const std::string& agent_profile,
                                   bool has_page,
                                   bool is_own);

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
