// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_CONVERSATION_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_CONVERSATION_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/prompt.h"
#include "chrome/common/munkin/agent_mode.h"
#include "components/tabs/public/tab_interface.h"

class BrowserWindowInterface;

namespace munkin {

class AgentProcess;
class AgentProtocol;
class AgentTask;
class AiService;
struct AgentToolResult;

// What has been asked and answered in a space.
class Conversation {
 public:
  // Something to do in the browser, instead of only answering.
  struct Task {
    // The id of the agent profile. Empty for the one that only uses this space.
    std::string profile;
    AgentChoice choice;
    AgentMode mode = AgentMode::kSupervised;
  };

  // What goes with a question.
  struct Attachments {
    std::vector<tabs::TabHandle> pages;
    // The text that's selected in the page that's showing.
    bool selection = false;
    // The titles and the addresses of the tabs of the space.
    bool tab_list = false;
    // A JPEG to look at, and a small copy of it to show, or both empty.
    std::vector<uint8_t> picture;
    std::vector<uint8_t> thumbnail;
    // Whether it's the last question again, with more things.
    bool is_retry = false;
    std::optional<Task> task;
    // The tab that the agent of the task has until it finishes.
    tabs::TabHandle given_tab = tabs::TabHandle::Null();
  };

  Conversation(AiService* service, const std::string& space);
  Conversation(const Conversation&) = delete;
  Conversation& operator=(const Conversation&) = delete;
  ~Conversation();

  bool is_busy() const { return is_busy_; }
  bool is_empty() const { return messages_.empty(); }

  AgentChoice GetChoice() const;
  // Without a value, it's the default one.
  void SetChoice(std::optional<AgentChoice> choice);

  // Asks something from `browser`. Does nothing if it's still answering.
  void Ask(BrowserWindowInterface* browser,
           const std::string& question,
           const Attachments& attachments);
  void Stop();
  void Clear();

  // Does what's in `indices` of the last answer's proposal in `browser`. The
  // rest is dismissed.
  void Apply(BrowserWindowInterface* browser, const std::set<size_t>& indices);

  // Returns the messages, for the page and for the disk.
  const base::ListValue& messages() const { return messages_; }
  void Load(base::ListValue messages);

  // Whether it's doing something in the browser now.
  bool HasLiveTask() const { return is_busy_ && turn_task_; }
  // The program that does it, or has just done it.
  AgentProgram GetTaskProgram() const { return turn_task_->choice.program; }
  // Only if there's a live task, for what's left of it.
  void SetMode(AgentMode mode);
  // Returns the last things that the person has asked for, the oldest first.
  std::vector<std::string> GetRequests() const;
  // Returns null if it isn't using the browser, nor has just done it.
  AgentTask* task() { return task_.get(); }

 private:
  void Send(base::WeakPtr<BrowserWindowInterface> browser,
            Prompt prompt,
            std::vector<SharedPage> pages);
  // `other_servers` is what FindOtherServers() returns. It's only needed to
  // open a program for a task.
  void SendWith(Prompt prompt,
                std::vector<SharedPage> pages,
                std::optional<std::vector<std::string>> other_servers);
  // Opens the program, if it isn't open. Returns the id of the error for the
  // page, or an empty string.
  std::string_view Open(std::optional<std::vector<std::string>> other_servers);
  void Flush();
  void OnLine(const std::string& line);
  void OnExit();
  void OnAnswered();
  void OnToolCalled(const base::Value& id, const AgentToolResult& result);
  // The browser is doing something for the program.
  void OnTaskChanged();
  // Puts what it has done in the answer. `state` is the one for the page.
  void UpdateTask(std::string_view state);
  void Fail(std::string_view error, std::string_view detail = "");
  void Close();

  base::DictValue& AddMessage(bool is_answer);
  // The answer that's arriving, or the last one.
  base::DictValue& GetAnswer();
  void UpdateAnswer(bool is_complete);
  void NotifyChanged();

  const raw_ref<AiService> service_;
  const std::string space_;
  std::optional<AgentChoice> choice_;

  base::ListValue messages_;
  bool is_busy_ = false;
  // The text of the answer that's arriving, with the block of the proposal.
  std::string answer_;
  // What it had said before using a tool.
  std::string said_;
  // The one of the last question, in case it has to be asked again.
  std::vector<uint8_t> picture_;
  // What it's doing, or has just done.
  std::optional<Task> turn_task_;
  tabs::TabHandle given_tab_ = tabs::TabHandle::Null();

  // What the last answer proposes, while it can be done.
  std::optional<Proposal> proposal_;
  base::WeakPtr<BrowserWindowInterface> proposal_browser_;
  // The ids of the spaces that the AI knows, in the order that it knows them.
  std::vector<std::string> spaces_;
  std::set<int> known_tabs_;

  std::unique_ptr<AgentProtocol> protocol_;
  std::unique_ptr<AgentProcess> process_;
  // The program and the folder that `process_` uses.
  AgentChoice open_choice_;
  // Only if `process_` can use the browser.
  std::unique_ptr<AgentTask> task_;
  // Whether the service knows the id that the program gave to this.
  bool has_told_id_ = false;
  // The text of the pages that the program already has, by tab.
  std::map<int, size_t> sent_pages_;

  base::OneShotTimer update_timer_;
  // Closes the program when it hasn't been used for a while.
  base::OneShotTimer idle_timer_;
  // For what's going on, until it stops.
  base::WeakPtrFactory<Conversation> turn_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_CONVERSATION_H_
