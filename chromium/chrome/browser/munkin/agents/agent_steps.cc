// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_steps.h"

#include <algorithm>
#include <utility>

namespace munkin {

AgentStep::AgentStep() = default;
AgentStep::AgentStep(const AgentStep&) = default;
AgentStep& AgentStep::operator=(const AgentStep&) = default;
AgentStep::~AgentStep() = default;

AgentSteps::AgentSteps(base::RepeatingClosure on_changed)
    : on_changed_(std::move(on_changed)) {}

AgentSteps::~AgentSteps() = default;

const AgentStep* AgentSteps::Find(int id) const {
  const auto step = std::ranges::find(steps_, id, &AgentStep::id);
  return step == steps_.end() ? nullptr : &*step;
}

bool AgentSteps::IsBusy() const {
  return !std::ranges::all_of(steps_, &AgentStep::is_done);
}

int AgentSteps::Put(const AgentStep& step) {
  int id = step.id;
  if (!id) {
    id = ++last_id_;
    if (steps_.size() == kMaxSteps) {
      steps_.pop_front();
    }
    steps_.push_back(step);
    steps_.back().id = id;
  } else {
    const auto changed = std::ranges::find(steps_, id, &AgentStep::id);
    if (changed == steps_.end()) {
      return id;
    }
    *changed = step;
  }
  on_changed_.Run();
  return id;
}

}  // namespace munkin
