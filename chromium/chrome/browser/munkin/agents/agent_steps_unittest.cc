// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_steps.h"

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

AgentStep MakeStep(const std::string& tool) {
  AgentStep step;
  step.entry.tool = tool;
  return step;
}

TEST(MunkinAgentStepsTest, ChangesTheOnesThatItHas) {
  int changes = 0;
  AgentSteps steps(base::BindRepeating([](int* count) { ++*count; }, &changes));
  AgentStep click = MakeStep("click");
  click.id = steps.Put(click);
  steps.Put(MakeStep("scroll"));
  EXPECT_TRUE(steps.IsBusy());

  click.entry.element = "Send";
  click.is_done = true;
  steps.Put(click);
  EXPECT_EQ(changes, 3);
  ASSERT_EQ(steps.all().size(), 2u);
  EXPECT_EQ(steps.all().front().entry.element, "Send");
  EXPECT_EQ(steps.all().back().entry.tool, "scroll");
  EXPECT_TRUE(steps.IsBusy());

  AgentStep scroll = steps.all().back();
  scroll.is_done = true;
  steps.Put(scroll);
  EXPECT_FALSE(steps.IsBusy());
}

TEST(MunkinAgentStepsTest, ForgetsTheOldest) {
  AgentSteps steps(base::DoNothing());
  AgentStep first = MakeStep("click");
  first.id = steps.Put(first);
  for (size_t i = 0; i < AgentSteps::kMaxSteps; ++i) {
    steps.Put(MakeStep("scroll"));
  }
  EXPECT_EQ(steps.all().size(), AgentSteps::kMaxSteps);
  EXPECT_FALSE(steps.Find(first.id));
  // It can finish after it's gone.
  first.is_done = true;
  steps.Put(first);
  EXPECT_FALSE(steps.Find(first.id));
}

}  // namespace
}  // namespace munkin
