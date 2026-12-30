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
#include "base/strings/string_util.h"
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
constexpr std::string_view kMetaServer = "io.modelcontextprotocol/serverInfo";

constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kUnsupportedVersion = -32022;

constexpr size_t kMaxCalls = 32;
constexpr size_t kMaxClientSize = 80;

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
    // An answer has no method, but this never asks for anything.
    if (!dict->contains("result") && !dict->contains("error")) {
      SendError(base::Value(), kInvalidRequest, "There's no method.");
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
          return call.second.id == *cancelled;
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

  Request request{.id = id->Clone()};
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
      client_ = GetClient(*client);
    }
  }

  const auto get_server_info = [&] {
    return base::DictValue()
        .Set("name", "munkin")
        .Set("title", "Munkin")
        .Set("version", version_);
  };
  if (*method == "initialize") {
    if (const base::DictValue* const client = params->FindDict("clientInfo")) {
      client_ = GetClient(*client);
    }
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
    base::DictValue result =
        base::DictValue()
            .Set("supportedVersions", base::ListValue().Append(kModernVersion))
            .Set("capabilities", GetCapabilities())
            .Set("instructions", GetToolInstructions())
            .Set("_meta",
                 base::DictValue().Set(kMetaServer, get_server_info()));
    SetNotCacheable(result);
    SendResult(request, std::move(result));
  } else if (*method == "ping") {
    SendResult(request, base::DictValue());
  } else if (*method == "tools/list") {
    base::DictValue result = base::DictValue().Set("tools", GetToolList());
    if (request.is_modern) {
      SetNotCacheable(result);
    }
    SendResult(request, std::move(result));
  } else if (*method == "tools/call") {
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
        return call.second.id == request.id;
      })) {
    SendError(std::move(request.id), kInvalidRequest,
              "There's already a request with this id.");
    return;
  }

  const int call = next_call_++;
  const bool is_full = calls_.size() >= kMaxCalls;
  calls_.emplace(call, std::move(request));
  if (is_full) {
    OnToolCalled(call, ToolOutput(true, {"too_many_calls: Wait for the answers "
                                         "of the other calls first."}));
    return;
  }
  base::DictValue checked =
      arguments ? arguments->GetDict().Clone() : base::DictValue();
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
}

void McpServer::OnToolCalled(int call, ToolOutput output) {
  // It isn't there if the program has cancelled it.
  auto node = calls_.extract(call);
  if (node.empty()) {
    return;
  }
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
  SendResult(node.mapped(), base::DictValue()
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
