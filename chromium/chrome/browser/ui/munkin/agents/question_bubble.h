// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_QUESTION_BUBBLE_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_QUESTION_BUBBLE_H_

namespace views {
class View;
class Widget;
}  // namespace views

namespace munkin {

class AgentsService;

// Shows what the agents ask the person, one question after another, under
// `anchor`, or where the pointer is if it's null. It starts with the one with
// the id `question`, if it's there. It closes when there are no more.
views::Widget* ShowQuestionBubble(views::View* anchor,
                                  AgentsService* service,
                                  int question = 0);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_QUESTION_BUBBLE_H_
