// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_MUNKIN_MCP_MCP_SERVER_H_
#define CHROME_MUNKIN_MCP_MCP_SERVER_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/common/munkin/agent_mode.h"

namespace munkin {

// The program that has opened the bridge.
struct McpClient {
  // What it calls itself.
  std::string name;
  // Whether it can ask the person things.
  bool can_ask = false;
  // The one that the person uses it in. It can change with each call, and only
  // some programs say it.
  std::optional<AgentMode> mode;
};

// What the browser asks the person inside the program.
struct PersonQuestion {
  std::string message;
  // The ways to say yes. `while_connected` is empty if it can only be once.
  std::string answers_title;
  std::string once;
  std::string while_connected;
};

enum class PersonAnswer {
  // The person has closed it without an answer, or nobody has seen it.
  kNone,
  kNo,
  kOnce,
  kWhileConnected,
};

// What a tool gives back, or why it didn't work.
struct ToolOutput {
  ToolOutput();
  ToolOutput(bool is_error,
             std::vector<std::string> texts,
             std::optional<std::vector<uint8_t>> picture = std::nullopt);
  ToolOutput(ToolOutput&&);
  ToolOutput& operator=(ToolOutput&&);
  ~ToolOutput();

  bool is_error = false;
  std::vector<std::string> texts;
  // A JPEG.
  std::optional<std::vector<uint8_t>> picture;
};

// Speaks the Model Context Protocol with the program that has opened the
// bridge: https://modelcontextprotocol.io. Programs use two kinds of versions,
// and it understands both. In the ones from before July of 2026 there's a
// greeting that decides the version, which is what it prefers. Since then every
// request says its own.
class McpServer {
 public:
  using OutputCallback = base::OnceCallback<void(ToolOutput)>;
  using CallToolCallback =
      base::RepeatingCallback<void(const std::string& tool,
                                   base::DictValue arguments,
                                   const McpClient& client,
                                   OutputCallback callback)>;
  using AnswerCallback = base::OnceCallback<void(PersonAnswer)>;
  using SendCallback = base::RepeatingCallback<void(const std::string& line)>;

  // `version` is the one of the browser.
  McpServer(std::string version, CallToolCallback call_tool, SendCallback send);
  McpServer(const McpServer&) = delete;
  McpServer& operator=(const McpServer&) = delete;
  ~McpServer();

  // Reads a message, which is a whole line.
  void Read(std::string_view line);
  // To tell the program about a line that was too long to read.
  void RejectLine();

  // Asks the person inside the program, instead of anything that was asked
  // before. Programs only expect questions during a call, so it waits for one.
  void Ask(PersonQuestion question, AnswerCallback callback);
  // Takes the question away, without an answer.
  void Forget();

  // Whether there are calls without an answer.
  bool is_busy() const;

 private:
  // What's needed to answer a request.
  struct Request {
    base::Value id;
    // Whether its version is one without a greeting.
    bool is_modern = false;
    // Whether the program can ask the person things while it waits.
    bool can_ask = false;
  };
  // One of a tool.
  struct Call {
    Request request;
    std::string tool;
    base::DictValue arguments;
    // In the versions without a greeting, a question is the answer of a call,
    // and the program makes the same call again with what the person says. In
    // the meantime the call has no request, and this is how it's known.
    std::string state;
    base::TimeTicks paused_time;
    // What the tool has given in the meantime.
    std::optional<ToolOutput> output;
  };
  struct Question {
    PersonQuestion question;
    AnswerCallback callback;
    // The id of its request, or the state of the call that waits for it. Empty
    // until it's sent.
    std::string id;
    // Whether it has a request of its own.
    bool is_request = false;
  };

  void CallTool(Request request, const base::DictValue& params);
  void OnToolCalled(int call, ToolOutput output);
  // Goes on with a call that was waiting for the person.
  void ResumeCall(Request request,
                  const std::string& state,
                  const std::string& tool,
                  const base::DictValue& arguments,
                  const base::DictValue& params);
  // Asks what there is to ask, if there's a call that can.
  void SendQuestion();
  // `response` is null if there has been an error instead.
  void OnAnswered(std::string_view id, const base::DictValue* response);

  void Send(base::DictValue message);
  void SendResult(const Request& request, base::DictValue result);
  void SendError(base::Value id,
                 int code,
                 std::string_view message,
                 base::DictValue data = base::DictValue());

  const std::string version_;
  const CallToolCallback call_tool_;
  const SendCallback send_;
  McpClient client_;
  // The ones that the browser is working on, or that wait for the person.
  std::map<int, Call> calls_;
  std::optional<Question> question_;
  int last_question_ = 0;
  int next_call_ = 1;
  base::WeakPtrFactory<McpServer> weak_factory_{this};
};

// Splits what the program writes into lines.
class LineReader {
 public:
  LineReader(base::RepeatingCallback<void(std::string)> on_line,
             base::RepeatingClosure on_too_long);
  ~LineReader();

  void Add(std::string_view text);

 private:
  const base::RepeatingCallback<void(std::string)> on_line_;
  const base::RepeatingClosure on_too_long_;
  std::string pending_;
  // Whether it's in the middle of one that is too long.
  bool is_skipping_ = false;
};

inline constexpr size_t kMaxLineSize = 4 * 1024 * 1024;

}  // namespace munkin

#endif  // CHROME_MUNKIN_MCP_MCP_SERVER_H_
