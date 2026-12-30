// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_tabs.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"

namespace munkin {

class AgentsService;
struct AgentLogEntry;

// A program that is using the browser. If the person opens it twice, there are
// two.
class Agent : public mojom::AgentHost {
 public:
  // `profile` is the id of the agent profile that it has asked for, or empty
  // for the usual one of the program with the id `program`.
  Agent(AgentsService* service,
        std::string program,
        std::string profile,
        std::string client);
  Agent(const Agent&) = delete;
  Agent& operator=(const Agent&) = delete;
  ~Agent() override;

  // Runs `on_disconnect`, which has to destroy this, once the program closes.
  mojo::PendingRemote<mojom::AgentHost> Bind(base::OnceClosure on_disconnect);

  base::WeakPtr<Agent> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

  const std::string& program() const { return program_; }
  // How it calls itself.
  const std::string& client() const { return client_; }
  // The file of the program that has opened the bridge, or empty if it isn't
  // known.
  const base::FilePath& opener() const { return opener_; }
  void set_opener(base::FilePath opener) { opener_ = std::move(opener); }

  // Returns what it can do now, or null if the person has taken it all away.
  const AgentProfile* GetProfile() const;

  // mojom::AgentHost:
  void CallTool(const std::string& tool,
                base::DictValue arguments,
                CallToolCallback callback) override;

 private:
  // Answers with what a tool gives, and writes it down.
  class Answer;

  void ListSpaces(const AgentProfile& profile, Answer answer);
  void ListTabs(const AgentProfile& profile,
                const base::DictValue& arguments,
                Answer answer);
  void ReadText(const AgentProfile& profile,
                const base::DictValue& arguments,
                Answer answer);
  void OnTextRead(int tab,
                  int offset,
                  int max_chars,
                  Answer answer,
                  std::optional<std::string> text);

  // Returns the tab with the id in `arguments` if it can read it now.
  // Otherwise, it answers why not.
  std::optional<AgentTab> FindTab(std::string_view id, Answer& answer);

  const raw_ref<AgentsService> service_;
  const std::string program_;
  const std::string profile_;
  const std::string client_;
  base::FilePath opener_;
  mojo::Receiver<mojom::AgentHost> receiver_{this};
  base::WeakPtrFactory<Agent> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_
