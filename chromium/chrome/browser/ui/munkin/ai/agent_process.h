// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROCESS_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROCESS_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/win/scoped_handle.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"

namespace base {
class SequencedTaskRunner;
}  // namespace base

namespace munkin {

// Returns the command line to run `launch.program` with its arguments.
std::wstring GetAgentCommandLine(const AgentLaunch& launch);

// A program that reads and writes lines. It closes with this object, even if
// the browser crashes.
class AgentProcess {
 public:
  using LineCallback = base::RepeatingCallback<void(const std::string&)>;

  // `on_exit` runs if the program closes on its own or can't be opened.
  AgentProcess(AgentLaunch launch,
               LineCallback on_line,
               base::OnceClosure on_exit);
  AgentProcess(const AgentProcess&) = delete;
  AgentProcess& operator=(const AgentProcess&) = delete;
  ~AgentProcess();

  void Write(const std::vector<std::string>& lines);

  // Lets the program end what it's doing for a moment, with no more to read.
  static void CloseSoon(std::unique_ptr<AgentProcess> process);

 private:
  class Input;

  void OnLine(const std::string& line);
  void OnExit();

  LineCallback on_line_;
  base::OnceClosure on_exit_;
  // What closes the program and the ones that it opens.
  base::win::ScopedHandle job_;
  const scoped_refptr<base::SequencedTaskRunner> input_runner_;
  std::unique_ptr<Input, base::OnTaskRunnerDeleter> input_;
  base::WeakPtrFactory<AgentProcess> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROCESS_H_
