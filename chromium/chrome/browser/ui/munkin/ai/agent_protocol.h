// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROTOCOL_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROTOCOL_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/values.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"

namespace munkin {

struct AgentModel {
  AgentModel();
  AgentModel(const AgentModel&);
  AgentModel(AgentModel&&);
  AgentModel& operator=(const AgentModel&);
  AgentModel& operator=(AgentModel&&);
  ~AgentModel();

  // For the ones that are kept, without those that can't be asked for.
  static std::vector<AgentModel> FromList(const base::ListValue& list);
  base::DictValue ToValue() const;

  // Empty for the one that the program uses on its own.
  std::string id;
  std::string name;
  std::vector<std::string> efforts;
  // Empty if the model can go without one.
  std::string default_effort;
};

struct AgentEvent {
  enum class Type {
    // More text of the answer.
    kText,
    // The answer is complete.
    kDone,
    // There won't be more answer. The text is what the program says about it,
    // and may be empty.
    kError,
    // The program doesn't confirm that it only has the tools that it should, so
    // it can't be used.
    kNotIsolated,
    // It uses a tool, so what it has said until now wasn't the answer.
    kTool,
  };

  Type type;
  std::string text;
};

// Something that the browser has to do for the program, and then give the
// result to AgentProtocol::AnswerTool().
struct AgentToolCall {
  base::Value id;
  std::string tool;
  base::DictValue arguments;
};

struct AgentToolResult {
  AgentToolResult();
  AgentToolResult(AgentToolResult&&);
  AgentToolResult& operator=(AgentToolResult&&);
  ~AgentToolResult();

  bool is_error = false;
  std::vector<std::string> texts;
  // A JPEG, or empty.
  std::vector<uint8_t> picture;
};

// Translates between a conversation and the lines that a program reads and
// writes, each of them with some JSON. It doesn't run anything.
class AgentProtocol {
 public:
  // `directory` is where the program runs. `tools` are the ones of the browser,
  // as in the Model Context Protocol, or nothing for a conversation without
  // them.
  static std::unique_ptr<AgentProtocol> Create(
      const AgentChoice& choice,
      const base::FilePath& directory,
      const std::string& instructions,
      std::optional<base::ListValue> tools = std::nullopt);
  // The same only to know the models, that some programs tell in another way.
  static std::unique_ptr<AgentProtocol> CreateForModels(
      AgentProgram program,
      const base::FilePath& directory,
      const std::string& instructions);

  AgentProtocol(const AgentProtocol&) = delete;
  AgentProtocol& operator=(const AgentProtocol&) = delete;
  virtual ~AgentProtocol();

  // Starts the conversation. If it's only to know the models, there won't be
  // anything else, and it's ready when it has told all of them.
  virtual void Start(bool only_models) = 0;
  // Asks something, that may have to wait until the program is ready. `picture`
  // is a JPEG, or empty, and only for the programs of CanSeePictures().
  void Ask(const std::string& text, const std::vector<uint8_t>& picture = {});
  // Reads what the program has written.
  void Read(std::string_view line);

  // Return what there is since the last time. Only the programs that don't use
  // the bridge have calls.
  std::vector<std::string> TakeLines();
  std::vector<AgentEvent> TakeEvents();
  std::vector<AgentToolCall> TakeToolCalls();
  // Gives the result of the call with the id `id`.
  virtual void AnswerTool(const base::Value& id, const AgentToolResult& result);

  // Empty if the program hasn't told anything new about them. Some of them only
  // tell the efforts of the model in use, see `MergeModels()`.
  std::vector<AgentModel> TakeModels();
  // Whether it can answer, or has told all the models.
  bool is_ready() const { return is_ready_; }
  // The id that the program has given to the conversation, or an empty string.
  const std::string& conversation() const { return conversation_; }

 protected:
  AgentProtocol();

  virtual void Send(const std::string& text,
                    const std::vector<uint8_t>& picture) = 0;
  virtual void OnMessage(const base::DictValue& message) = 0;

  // Sends the questions that were waiting, and the next ones right away.
  void SetReady();
  void Write(base::DictValue message);
  void AddText(std::string_view text);
  // Leaves an empty line before the next text, if there's already some.
  void StartParagraph();
  void AddTool();
  void AddToolCall(AgentToolCall call);
  void AddDone();
  void AddError(std::string_view text,
                AgentEvent::Type type = AgentEvent::Type::kError);

  std::vector<AgentModel> models_;
  std::string conversation_;

 private:
  bool is_ready_ = false;
  bool has_text_ = false;
  bool needs_break_ = false;
  std::vector<std::pair<std::string, std::vector<uint8_t>>> waiting_;
  std::vector<std::string> lines_;
  std::vector<AgentEvent> events_;
  std::vector<AgentToolCall> tool_calls_;
};

// Puts `models` in the place of `known`, that keeps what they don't tell.
void MergeModels(std::vector<AgentModel>& known,
                 std::vector<AgentModel> models);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROTOCOL_H_
