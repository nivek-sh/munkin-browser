// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/munkin_mcp/mcp_server.h"

#include <algorithm>
#include <array>
#include <utility>

#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/unguessable_token.h"
#include "chrome/munkin_mcp/tools.h"

namespace munkin {

namespace {

// The one where every request says its version.
constexpr std::string_view kModernVersion = "2026-07-28";
// The ones with a greeting, from the newest one.
constexpr auto kGreetingVersions = std::to_array<std::string_view>(
    {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"});

constexpr std::string_view kMetaVersion =
    "io.modelcontextprotocol/protocolVersion";
constexpr std::string_view kMetaClient = "io.modelcontextprotocol/clientInfo";
constexpr std::string_view kMetaCapabilities =
    "io.modelcontextprotocol/clientCapabilities";

// Where Codex says how each conversation is set up.
constexpr std::string_view kMetaCodexTurn = "x-codex-turn-metadata";

constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kUnsupportedVersion = -32022;

constexpr size_t kMaxCalls = 32;
constexpr size_t kMaxClientSize = 80;

// How long a call waits for the program to make it again. It's what the browser
// waits for the person.
constexpr base::TimeDelta kTimeToResume = base::Minutes(10);

constexpr std::string_view kAskMethod = "elicitation/create";
// The names of the question and of its answers. Programs know these answers,
// and T3 Code makes buttons with them.
constexpr std::string_view kQuestionName = "munkin";
constexpr std::string_view kAnswerName = "answer";
constexpr std::string_view kOnce = "once";
constexpr std::string_view kSession = "session";

std::string GetClient(const base::DictValue& info) {
  const std::string* name = info.FindString("title");
  if (!name || name->empty()) {
    name = info.FindString("name");
  }
  if (!name) {
    return std::string();
  }
  const std::string* const version = info.FindString("version");
  return std::string(base::TruncateUTF8ToByteSize(
      version ? base::StrCat({*name, " ", *version}) : *name, kMaxClientSize));
}

// Whether a program with `capabilities` can ask the person something with a
// form. It's what it means if it doesn't say how.
bool CanAsk(const base::DictValue* capabilities) {
  const base::DictValue* const ways =
      capabilities ? capabilities->FindDict("elicitation") : nullptr;
  return ways && (ways->empty() || ways->contains("form"));
}

// Returns the mode that a call with `meta` says that its program is in. Only
// Codex does it.
std::optional<AgentMode> GetMode(const base::DictValue* meta) {
  const base::Value* const turn = meta ? meta->Find(kMetaCodexTurn) : nullptr;
  if (!turn) {
    return std::nullopt;
  }
  std::optional<base::DictValue> read;
  if (turn->is_string()) {
    read = base::JSONReader::ReadDict(turn->GetString(), base::JSON_PARSE_RFC);
  }
  const base::DictValue* const dict = read ? &*read : turn->GetIfDict();
  const std::string* const sandbox =
      dict ? dict->FindString("sandbox_mode") : nullptr;
  if (!sandbox) {
    return std::nullopt;
  }
  if (*sandbox == "danger-full-access") {
    return AgentMode::kFull;
  }
  if (*sandbox == "workspace-write") {
    // Whether an AI looks at what it asks for before the person.
    return dict->FindBool("auto_review_enabled").value_or(false)
               ? AgentMode::kAuto
               : AgentMode::kBrowse;
  }
  return AgentMode::kSupervised;
}

base::DictValue DescribeQuestion(const PersonQuestion& question) {
  base::DictValue schema = base::DictValue()
                               .Set("type", "object")
                               .Set("properties", base::DictValue());
  if (!question.while_connected.empty()) {
    const auto describe = [](std::string_view value, const std::string& title) {
      return base::DictValue().Set("const", value).Set("title", title);
    };
    schema.FindDict("properties")
        ->Set(kAnswerName,
              base::DictValue()
                  .Set("type", "string")
                  .Set("title", question.answers_title)
                  .Set("oneOf", base::ListValue()
                                    .Append(describe(kOnce, question.once))
                                    .Append(describe(kSession,
                                                     question.while_connected)))
                  .Set("default", kOnce));
    schema.Set("required", base::ListValue().Append(kAnswerName));
  }
  return base::DictValue()
      .Set("mode", "form")
      .Set("message", question.message)
      .Set("requestedSchema", std::move(schema));
}

PersonAnswer ReadAnswer(const PersonQuestion& question,
                        const base::DictValue& response) {
  const std::string* const action = response.FindString("action");
  if (action && *action == "decline") {
    return PersonAnswer::kNo;
  }
  if (!action || *action != "accept") {
    return PersonAnswer::kNone;
  }
  const base::DictValue* const content = response.FindDict("content");
  const std::string* const answer =
      content ? content->FindString(kAnswerName) : nullptr;
  return answer && *answer == kSession && !question.while_connected.empty()
             ? PersonAnswer::kWhileConnected
             : PersonAnswer::kOnce;
}

base::DictValue GetCapabilities() {
  // The list of tools never changes while it runs.
  return base::DictValue().Set("tools", base::DictValue());
}

base::ListValue GetToolList() {
  base::ListValue tools;
  for (const Tool& tool : GetTools()) {
    tools.Append(DescribeTool(tool));
  }
  return tools;
}

// A program that opens the bridge again, after an update, has to ask again.
void SetNotCacheable(base::DictValue& result) {
  result.Set("ttlMs", 0);
  result.Set("cacheScope", "private");
}

}  // namespace

ToolOutput::ToolOutput() = default;
ToolOutput::ToolOutput(bool is_error,
                       std::vector<std::string> texts,
                       std::optional<std::vector<uint8_t>> picture)
    : is_error(is_error),
      texts(std::move(texts)),
      picture(std::move(picture)) {}
ToolOutput::ToolOutput(ToolOutput&&) = default;
ToolOutput& ToolOutput::operator=(ToolOutput&&) = default;
ToolOutput::~ToolOutput() = default;

McpServer::McpServer(std::string version,
                     CallToolCallback call_tool,
                     SendCallback send)
    : version_(std::move(version)),
      call_tool_(std::move(call_tool)),
      send_(std::move(send)) {}

McpServer::~McpServer() = default;

void McpServer::Read(std::string_view line) {
  if (base::TrimWhitespaceASCII(line, base::TRIM_ALL).empty()) {
    return;
  }
  const std::optional<base::Value> message =
      base::JSONReader::Read(line, base::JSON_PARSE_RFC);
  if (!message) {
    SendError(base::Value(), kParseError, "That isn't JSON.");
    return;
  }
  const base::DictValue* const dict = message->GetIfDict();
  if (!dict) {
    SendError(base::Value(), kInvalidRequest, "Send one request at a time.");
    return;
  }
  const std::string* const method = dict->FindString("method");
  const base::Value* const id = dict->Find("id");
  if (!method) {
    if (!dict->contains("result") && !dict->contains("error")) {
      SendError(base::Value(), kInvalidRequest, "There's no method.");
    } else if (id && id->is_string()) {
      OnAnswered(id->GetString(), dict->FindDict("result"));
    }
    return;
  }
  const base::DictValue empty;
  const base::DictValue* params = dict->FindDict("params");
  if (!params) {
    params = &empty;
  }

  if (!id) {
    if (*method == "notifications/cancelled") {
      if (const base::Value* const cancelled = params->Find("requestId")) {
        // Its answer isn't expected anymore.
        std::erase_if(calls_, [&](const auto& call) {
          return call.second.state.empty() &&
                 call.second.request.id == *cancelled;
        });
      }
    }
    return;
  }
  if (!id->is_string() && !id->is_int() && !id->is_double()) {
    SendError(base::Value(), kInvalidRequest,
              "The id has to be a string or a number.");
    return;
  }

  Request request{.id = id->Clone(), .can_ask = client_.can_ask};
  const base::DictValue* const meta = params->FindDict("_meta");
  if (const base::Value* const version =
          meta ? meta->Find(kMetaVersion) : nullptr) {
    if (!version->is_string() || version->GetString() != kModernVersion) {
      SendError(std::move(request.id), kUnsupportedVersion,
                "Unsupported protocol version",
                base::DictValue()
                    .Set("supported", base::ListValue().Append(kModernVersion))
                    .Set("requested", version->Clone()));
      return;
    }
    request.is_modern = true;
    if (const base::DictValue* const client = meta->FindDict(kMetaClient)) {
      client_.name = GetClient(*client);
    }
    request.can_ask = CanAsk(meta->FindDict(kMetaCapabilities));
    client_.can_ask = request.can_ask;
  }

  const auto get_server_info = [&] {
    return base::DictValue()
        .Set("name", "munkin")
        .Set("title", "Munkin")
        .Set("version", version_);
  };
  if (*method == "initialize") {
    if (const base::DictValue* const client = params->FindDict("clientInfo")) {
      client_.name = GetClient(*client);
    }
    client_.can_ask = CanAsk(params->FindDict("capabilities"));
    const std::string* const version = params->FindString("protocolVersion");
    const auto known =
        std::ranges::find(kGreetingVersions, version ? *version : "");
    SendResult(request,
               base::DictValue()
                   .Set("protocolVersion", known == kGreetingVersions.end()
                                               ? kGreetingVersions.front()
                                               : *known)
                   .Set("capabilities", GetCapabilities())
                   .Set("serverInfo", get_server_info())
                   .Set("instructions", GetToolInstructions()));
  } else if (*method == "server/discover") {
    // So that the programs that know both kinds of versions use a greeting: in
    // the others a question can't be taken away once the person has answered it
    // in the browser, and the program waits for them again.
    SendError(std::move(request.id), kMethodNotFound, "Method not found");
  } else if (*method == "ping") {
    SendResult(request, base::DictValue());
  } else if (*method == "tools/list") {
    base::DictValue result = base::DictValue().Set("tools", GetToolList());
    if (request.is_modern) {
      SetNotCacheable(result);
    }
    SendResult(request, std::move(result));
  } else if (*method == "tools/call") {
    client_.mode = GetMode(meta);
    CallTool(std::move(request), *params);
  } else {
    SendError(std::move(request.id), kMethodNotFound, "Method not found");
  }
}

void McpServer::RejectLine() {
  SendError(base::Value(), kInvalidRequest, "The message is too long.");
}

void McpServer::CallTool(Request request, const base::DictValue& params) {
  const std::string* const name = params.FindString("name");
  const Tool* const tool = name ? FindTool(*name) : nullptr;
  const base::Value* const arguments = params.Find("arguments");
  if (!tool) {
    SendError(std::move(request.id), kInvalidParams,
              name ? base::StrCat({"Unknown tool: ", *name})
                   : "There's no name of a tool.");
    return;
  }
  if (arguments && !arguments->is_dict()) {
    SendError(std::move(request.id), kInvalidParams,
              "The arguments have to be an object.");
    return;
  }
  if (std::ranges::any_of(calls_, [&](const auto& call) {
        return call.second.state.empty() &&
               call.second.request.id == request.id;
      })) {
    SendError(std::move(request.id), kInvalidRequest,
              "There's already a request with this id.");
    return;
  }
  base::DictValue checked =
      arguments ? arguments->GetDict().Clone() : base::DictValue();
  if (const std::string* const state = params.FindString("requestState")) {
    ResumeCall(std::move(request), *state, *name, checked, params);
    return;
  }

  const int call = next_call_++;
  const bool is_full = calls_.size() >= kMaxCalls;
  calls_.emplace(call, Call{.request = std::move(request),
                            .tool = *name,
                            .arguments = checked.Clone()});
  if (is_full) {
    OnToolCalled(call, ToolOutput(true, {"too_many_calls: Wait for the answers "
                                         "of the other calls first."}));
    return;
  }
  if (const std::optional<std::string> error = CheckArguments(*tool, checked)) {
    // The AI can read it and try again, unlike the errors of the protocol.
    OnToolCalled(
        call,
        ToolOutput(true, {base::StrCat({"invalid_arguments: ", *error})}));
    return;
  }
  call_tool_.Run(*name, std::move(checked), client_,
                 base::BindOnce(&McpServer::OnToolCalled,
                                weak_factory_.GetWeakPtr(), call));
  // There may be one from before the call.
  SendQuestion();
}

void McpServer::ResumeCall(Request request,
                           const std::string& state,
                           const std::string& tool,
                           const base::DictValue& arguments,
                           const base::DictValue& params) {
  const auto it = std::ranges::find_if(calls_, [&](const auto& call) {
    return !state.empty() && call.second.state == state &&
           call.second.tool == tool && call.second.arguments == arguments;
  });
  if (it == calls_.end()) {
    SendError(std::move(request.id), kInvalidParams,
              "This call doesn't wait for anything anymore. Make it again "
              "without requestState.");
    return;
  }
  const int id = it->first;
  Call& call = it->second;
  call.request = std::move(request);
  call.state.clear();
  const base::DictValue* const responses = params.FindDict("inputResponses");
  OnAnswered(state, responses ? responses->FindDict(kQuestionName) : nullptr);
  if (call.output) {
    OnToolCalled(id, *std::exchange(call.output, std::nullopt));
  } else {
    SendQuestion();
  }
}

void McpServer::Ask(PersonQuestion question, AnswerCallback callback) {
  Forget();
  question_.emplace(std::move(question), std::move(callback));
  SendQuestion();
}

void McpServer::Forget() {
  if (!question_) {
    return;
  }
  const Question question = *std::exchange(question_, std::nullopt);
  // Without one, the call that waits for it goes on when the program makes it
  // again.
  if (question.is_request) {
    Send(base::DictValue()
             .Set("method", "notifications/cancelled")
             .Set("params", base::DictValue()
                                .Set("requestId", question.id)
                                .Set("reason", "It has an answer already.")));
  }
}

void McpServer::SendQuestion() {
  if (!question_ || !question_->id.empty()) {
    return;
  }
  // The newest call is the most likely to have caused it, but any of them does.
  const auto it =
      std::find_if(calls_.rbegin(), calls_.rend(), [](const auto& call) {
        return call.second.state.empty() && call.second.request.can_ask;
      });
  if (it == calls_.rend()) {
    return;
  }
  base::DictValue ask =
      base::DictValue()
          .Set("method", kAskMethod)
          .Set("params", DescribeQuestion(question_->question));
  if (!it->second.request.is_modern) {
    question_->id =
        base::StrCat({"ask-", base::NumberToString(++last_question_)});
    question_->is_request = true;
    Send(std::move(ask).Set("id", question_->id));
    return;
  }

  const base::TimeTicks now = base::TimeTicks::Now();
  Call& call = it->second;
  call.state = base::UnguessableToken::Create().ToString();
  call.paused_time = now;
  question_->id = call.state;
  Send(base::DictValue()
           .Set("id", call.request.id.Clone())
           .Set("result",
                base::DictValue()
                    .Set("resultType", "input_required")
                    .Set("inputRequests",
                         base::DictValue().Set(kQuestionName, std::move(ask)))
                    .Set("requestState", call.state)));
  std::erase_if(calls_, [&](const auto& each) {
    return !each.second.state.empty() &&
           now - each.second.paused_time > kTimeToResume;
  });
}

void McpServer::OnAnswered(std::string_view id,
                           const base::DictValue* response) {
  // It can be the answer to one that doesn't matter anymore.
  if (id.empty() || !question_ || question_->id != id) {
    return;
  }
  Question question = *std::exchange(question_, std::nullopt);
  std::move(question.callback)
      .Run(response ? ReadAnswer(question.question, *response)
                    : PersonAnswer::kNone);
}

bool McpServer::is_busy() const {
  return std::ranges::any_of(
      calls_, [](const auto& call) { return call.second.state.empty(); });
}

void McpServer::OnToolCalled(int call, ToolOutput output) {
  const auto it = calls_.find(call);
  // It isn't there if the program has cancelled it.
  if (it == calls_.end()) {
    return;
  }
  if (!it->second.state.empty()) {
    it->second.output = std::move(output);
    return;
  }
  const Request request = std::move(it->second.request);
  calls_.erase(it);
  base::ListValue content;
  for (std::string& text : output.texts) {
    content.Append(
        base::DictValue().Set("type", "text").Set("text", std::move(text)));
  }
  if (output.picture) {
    content.Append(base::DictValue()
                       .Set("type", "image")
                       .Set("data", base::Base64Encode(*output.picture))
                       .Set("mimeType", "image/jpeg"));
  }
  SendResult(request, base::DictValue()
                          .Set("content", std::move(content))
                          .Set("isError", output.is_error));
}

void McpServer::Send(base::DictValue message) {
  message.Set("jsonrpc", "2.0");
  // It has no line breaks: they're escaped.
  if (const std::optional<std::string> line = base::WriteJson(message)) {
    send_.Run(*line);
  }
}

void McpServer::SendResult(const Request& request, base::DictValue result) {
  if (request.is_modern) {
    result.Set("resultType", "complete");
  }
  Send(base::DictValue()
           .Set("id", request.id.Clone())
           .Set("result", std::move(result)));
}

void McpServer::SendError(base::Value id,
                          int code,
                          std::string_view message,
                          base::DictValue data) {
  base::DictValue error =
      base::DictValue().Set("code", code).Set("message", message);
  if (!data.empty()) {
    error.Set("data", std::move(data));
  }
  Send(base::DictValue()
           .Set("id", std::move(id))
           .Set("error", std::move(error)));
}

LineReader::LineReader(base::RepeatingCallback<void(std::string)> on_line,
                       base::RepeatingClosure on_too_long)
    : on_line_(std::move(on_line)), on_too_long_(std::move(on_too_long)) {}

LineReader::~LineReader() = default;

void LineReader::Add(std::string_view text) {
  while (!text.empty()) {
    const size_t end = text.find('\n');
    const std::string_view part = text.substr(0, end);
    if (!is_skipping_ && pending_.size() + part.size() > kMaxLineSize) {
      is_skipping_ = true;
      pending_.clear();
      pending_.shrink_to_fit();
      on_too_long_.Run();
    }
    if (!is_skipping_) {
      pending_.append(part);
    }
    if (end == std::string_view::npos) {
      return;
    }
    if (!is_skipping_) {
      on_line_.Run(std::exchange(pending_, std::string()));
    }
    is_skipping_ = false;
    text.remove_prefix(end + 1);
  }
}

}  // namespace munkin
