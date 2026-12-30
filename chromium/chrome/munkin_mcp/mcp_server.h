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
#include "base/values.h"

namespace munkin {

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
// greeting that decides the version. Since then every request says its own.
class McpServer {
 public:
  using OutputCallback = base::OnceCallback<void(ToolOutput)>;
  // `client` is what the program calls itself.
  using CallToolCallback =
      base::RepeatingCallback<void(const std::string& tool,
                                   base::DictValue arguments,
                                   const std::string& client,
                                   OutputCallback callback)>;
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

  // Whether there are calls without an answer.
  bool is_busy() const { return !calls_.empty(); }

 private:
  // What's needed to answer a request.
  struct Request {
    base::Value id;
    // Whether its version is one without a greeting.
    bool is_modern = false;
  };

  void CallTool(Request request, const base::DictValue& params);
  void OnToolCalled(int call, ToolOutput output);

  void Send(base::DictValue message);
  void SendResult(const Request& request, base::DictValue result);
  void SendError(base::Value id,
                 int code,
                 std::string_view message,
                 base::DictValue data = base::DictValue());

  const std::string version_;
  const CallToolCallback call_tool_;
  const SendCallback send_;
  std::string client_;
  // The ones that the browser is working on.
  std::map<int, Request> calls_;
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
