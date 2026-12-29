// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_CONVERSATION_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_CONVERSATION_H_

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
#include "components/tabs/public/tab_interface.h"

class BrowserWindowInterface;

namespace munkin {

class AgentProcess;
class AgentProtocol;
class AiService;

// What has been asked and answered in a space.
class Conversation {
 public:
  // What goes with a question.
  struct Attachments {
    std::vector<tabs::TabHandle> pages;
    // The text that's selected in the page that's showing.
    bool selection = false;
    // The titles and the addresses of the tabs of the space.
    bool tab_list = false;
    // Whether it's the last question again, with more things.
    bool is_retry = false;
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

 private:
  void Send(base::WeakPtr<BrowserWindowInterface> browser,
            Prompt prompt,
            std::vector<SharedPage> pages);
  // Opens the program, if it isn't open.
  bool Open();
  void Flush();
  void OnLine(const std::string& line);
  void OnExit();
  void OnAnswered();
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
