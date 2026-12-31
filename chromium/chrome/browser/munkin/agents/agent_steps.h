// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_STEPS_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_STEPS_H_

#include <string>

#include "base/containers/circular_deque.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "ui/gfx/geometry/rect.h"

namespace munkin {

// Something that an agent does, for the person who watches it.
struct AgentStep {
  AgentStep();
  AgentStep(const AgentStep&);
  AgentStep& operator=(const AgentStep&);
  ~AgentStep();

  // Different for each one of an agent, and higher than the ones before.
  int id = 0;
  // What is written down too.
  AgentLogEntry entry;
  // The id of the page or the tab, or empty if it has nothing to do with one.
  std::string page;
  // The number of the element in its page, or 0 if there's none.
  int ref = 0;
  // Where the element was, from the corner of the page in view.
  gfx::Rect bounds;
  bool is_done = false;
};

// The last steps of an agent. They are only here, and go away with it.
class AgentSteps {
 public:
  static constexpr size_t kMaxSteps = 200;

  // `on_changed` runs after each change.
  explicit AgentSteps(base::RepeatingClosure on_changed);
  AgentSteps(const AgentSteps&) = delete;
  AgentSteps& operator=(const AgentSteps&) = delete;
  ~AgentSteps();

  base::WeakPtr<AgentSteps> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

  // The oldest first.
  const base::circular_deque<AgentStep>& all() const { return steps_; }
  // Returns null if it's gone.
  const AgentStep* Find(int id) const;
  // Whether there's one that hasn't finished.
  bool IsBusy() const;

  // Adds `step`, or changes the one with its id. Returns its id, which it gives
  // to the new ones.
  int Put(const AgentStep& step);

 private:
  const base::RepeatingClosure on_changed_;
  int last_id_ = 0;
  base::circular_deque<AgentStep> steps_;
  base::WeakPtrFactory<AgentSteps> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_STEPS_H_
