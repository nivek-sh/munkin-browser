// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_protocol.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"

namespace munkin {

namespace {

// Returns the text in `path`, or an empty one.
std::string_view GetText(const base::DictValue& dict, std::string_view path) {
  const std::string* const text = dict.FindStringByDottedPath(path);
  return text ? std::string_view(*text) : std::string_view();
}

const base::ListValue& GetList(const base::DictValue& dict,
                               std::string_view path) {
  static const base::NoDestructor<base::ListValue> kEmpty;
  const base::ListValue* const list = dict.FindListByDottedPath(path);
  return list ? *list : *kEmpty;
}

base::DictValue TextBlock(const std::string& text) {
  return base::DictValue().Set("type", "text").Set("text", text);
}

// Keeps `model` only if it can be asked for later.
void AddModel(std::vector<AgentModel>& models, AgentModel model) {
  if (!model.id.empty() && !IsSafeId(model.id)) {
    return;
  }
  std::erase_if(model.efforts,
                [](const std::string& effort) { return !IsSafeId(effort); });
  if (model.name.empty()) {
    model.name = model.id;
  }
  models.push_back(std::move(model));
}

// Claude Code, with its own format.
class ClaudeProtocol : public AgentProtocol {
 public:
  // AgentProtocol:
  void Start(bool only_models) override {
    Write(base::DictValue()
              .Set("type", "control_request")
              .Set("request_id", "munkin")
              .Set("request", base::DictValue().Set("subtype", "initialize")));
    SetReady();
  }

 private:
  // AgentProtocol:
  void Send(const std::string& text) override {
    Write(base::DictValue()
              .Set("type", "user")
              .Set("message",
                   base::DictValue().Set("role", "user").Set("content", text))
              .Set("parent_tool_use_id", base::Value())
              .Set("session_id", ""));
  }

  void OnMessage(const base::DictValue& message) override {
    const std::string_view type = GetText(message, "type");
    if (type == "stream_event") {
      const std::string_view event = GetText(message, "event.type");
      if (event == "content_block_start") {
        StartParagraph();
      } else if (event == "content_block_delta" &&
                 GetText(message, "event.delta.type") == "text_delta") {
        AddText(GetText(message, "event.delta.text"));
      }
    } else if (type == "result") {
      if (message.FindBool("is_error").value_or(false) ||
          GetText(message, "subtype") != "success") {
        AddError(GetText(message, "result"));
      } else {
        AddDone();
      }
    } else if (type == "system" && GetText(message, "subtype") == "init") {
      if (!GetList(message, "tools").empty() ||
          !GetList(message, "mcp_servers").empty()) {
        AddError("", AgentEvent::Type::kNotIsolated);
      }
    } else if (type == "control_response") {
      std::string own_model;
      for (const base::Value& item :
           GetList(message, "response.response.models")) {
        const base::DictValue* const dict = item.GetIfDict();
        if (!dict) {
          continue;
        }
        AgentModel model;
        model.id = GetText(*dict, "value");
        model.name = GetText(*dict, "displayName");
        // What it uses without any.
        if (model.id == "default") {
          model.id.clear();
          model.name = own_model = GetText(*dict, "resolvedModel");
        } else if (!own_model.empty() &&
                   (model.id == own_model ||
                    GetText(*dict, "resolvedModel") == own_model)) {
          // The same model, now with a name for people.
          for (AgentModel& other : models_) {
            if (other.id.empty() && !model.name.empty()) {
              other.name = model.name;
            }
          }
          own_model.clear();
        }
        for (const base::Value& effort :
             GetList(*dict, "supportedEffortLevels")) {
          if (effort.is_string()) {
            model.efforts.push_back(effort.GetString());
          }
        }
        AddModel(models_, std::move(model));
      }
    }
  }
};

// The ones that use JSON-RPC.
class RpcProtocol : public AgentProtocol {
 protected:
  void Request(int id, std::string_view method, base::DictValue params) {
    Write(base::DictValue()
              .Set("jsonrpc", "2.0")
              .Set("id", id)
              .Set("method", method)
              .Set("params", std::move(params)));
  }

  virtual void OnResult(int id, const base::DictValue& result) = 0;
  virtual void OnFailure(int id, std::string_view error) = 0;
  virtual void OnNotification(std::string_view method,
                              const base::DictValue& params) = 0;

 private:
  // AgentProtocol:
  void OnMessage(const base::DictValue& message) override {
    static const base::NoDestructor<base::DictValue> kEmpty;
    const std::string_view method = GetText(message, "method");
    const base::Value* const id = message.Find("id");
    if (!method.empty() && id) {
      // It asks for permission to do something, or for something that Munkin
      // doesn't have. Neither of them happens.
      Write(base::DictValue()
                .Set("jsonrpc", "2.0")
                .Set("id", id->Clone())
                .Set("error", base::DictValue()
                                  .Set("code", -32601)
                                  .Set("message", "Not supported")));
    } else if (!method.empty()) {
      const base::DictValue* const params = message.FindDict("params");
      OnNotification(method, params ? *params : *kEmpty);
    } else if (id && id->is_int()) {
      if (message.Find("error")) {
        OnFailure(id->GetInt(), GetText(message, "error.message"));
      } else {
        const base::DictValue* const result = message.FindDict("result");
        OnResult(id->GetInt(), result ? *result : *kEmpty);
      }
    }
  }
};

// The app server of Codex.
class CodexProtocol : public RpcProtocol {
 public:
  CodexProtocol(const AgentChoice& choice,
                const base::FilePath& directory,
                const std::string& instructions)
      : choice_(choice), directory_(directory), instructions_(instructions) {}

  // AgentProtocol:
  void Start(bool only_models) override {
    Request(kInitialize, "initialize",
            base::DictValue()
                .Set("clientInfo", base::DictValue()
                                       .Set("name", "munkin")
                                       .Set("title", "Munkin")
                                       .Set("version", "1"))
                .Set("capabilities", base::DictValue()
                                         .Set("experimentalApi", true)
                                         .Set("requestAttestation", false)));
    Write(base::DictValue().Set("method", "initialized"));
    Request(kModels, "model/list", base::DictValue());
    if (only_models) {
      return;
    }
    base::DictValue params =
        base::DictValue()
            .Set("ephemeral", true)
            .Set("isolatedDynamicTools", true)
            .Set("dynamicTools", base::ListValue())
            .Set("environments", base::ListValue())
            .Set("approvalPolicy", "never")
            .Set("sandbox", "read-only")
            .Set("cwd", directory_.AsUTF8Unsafe())
            .Set("baseInstructions", instructions_)
            .Set("developerInstructions", "Follow the base instructions.");
    if (IsSafeId(choice_.model)) {
      params.Set("model", choice_.model);
    }
    Request(kThread, "thread/start", std::move(params));
  }

 private:
  enum RequestId { kInitialize = 1, kModels, kThread, kTurn };
  static constexpr int kMaxPages = 20;

  // AgentProtocol:
  void Send(const std::string& text) override {
    base::DictValue params =
        base::DictValue()
            .Set("threadId", conversation_)
            .Set("input", base::ListValue().Append(TextBlock(text)));
    if (IsSafeId(choice_.effort)) {
      params.Set("effort", choice_.effort);
    }
    Request(kTurn, "turn/start", std::move(params));
  }

  // RpcProtocol:
  void OnResult(int id, const base::DictValue& result) override {
    if (id == kThread) {
      // A version that doesn't know this would ignore it.
      if (!result.FindBool("isolatedDynamicTools").value_or(false)) {
        AddError("", AgentEvent::Type::kNotIsolated);
        return;
      }
      conversation_ = GetText(result, "thread.id");
      SetReady();
    } else if (id == kModels) {
      for (const base::Value& item : GetList(result, "data")) {
        const base::DictValue* const dict = item.GetIfDict();
        if (!dict || dict->FindBool("hidden").value_or(false)) {
          continue;
        }
        AgentModel model;
        model.id = GetText(*dict, "model");
        model.name = GetText(*dict, "displayName");
        for (const base::Value& effort :
             GetList(*dict, "supportedReasoningEfforts")) {
          if (effort.is_dict()) {
            model.efforts.emplace_back(
                GetText(effort.GetDict(), "reasoningEffort"));
          }
        }
        if (dict->FindBool("isDefault").value_or(false)) {
          AgentModel own = model;
          own.id.clear();
          AddModel(listed_models_, std::move(own));
        }
        AddModel(listed_models_, std::move(model));
      }
      const std::string_view next = GetText(result, "nextCursor");
      if (!next.empty() && ++pages_ < kMaxPages) {
        Request(kModels, "model/list", base::DictValue().Set("cursor", next));
      } else {
        models_ = std::move(listed_models_);
      }
    }
  }
  void OnFailure(int id, std::string_view error) override {
    if (id == kModels) {
      models_ = std::move(listed_models_);
    } else {
      AddError(error);
    }
  }
  void OnNotification(std::string_view method,
                      const base::DictValue& params) override {
    if (method == "item/agentMessage/delta") {
      AddText(GetText(params, "delta"));
    } else if (method == "item/started") {
      StartParagraph();
    } else if (method == "turn/completed") {
      if (GetText(params, "turn.status") == "completed") {
        AddDone();
      } else {
        AddError(GetText(params, "turn.error.message"));
      }
    }
  }

  const AgentChoice choice_;
  const base::FilePath directory_;
  const std::string instructions_;
  // The ones of the pages of the list that have arrived.
  std::vector<AgentModel> listed_models_;
  int pages_ = 0;
};

// The Agent Client Protocol, that OpenCode speaks.
class AcpProtocol : public RpcProtocol {
 public:
  AcpProtocol(const AgentChoice& choice, const base::FilePath& directory)
      : choice_(choice), directory_(directory) {}

  // AgentProtocol:
  void Start(bool only_models) override {
    only_models_ = only_models;
    Request(
        kInitialize, "initialize",
        base::DictValue()
            .Set("protocolVersion", 1)
            .Set("clientCapabilities",
                 base::DictValue()
                     .Set("fs", base::DictValue()
                                    .Set("readTextFile", false)
                                    .Set("writeTextFile", false))
                     .Set("terminal", false))
            .Set("clientInfo",
                 base::DictValue().Set("name", "munkin").Set("version", "1")));
    Request(kSession, "session/new",
            base::DictValue()
                .Set("cwd", directory_.AsUTF8Unsafe())
                .Set("mcpServers", base::ListValue()));
  }

 private:
  enum RequestId {
    kInitialize = 1,
    kSession,
    kModel,
    kEffort,
    kPrompt,
  };

  // AgentProtocol:
  void Send(const std::string& text) override {
    Request(kPrompt, "session/prompt",
            base::DictValue()
                .Set("sessionId", conversation_)
                .Set("prompt", base::ListValue().Append(TextBlock(text))));
  }

  // RpcProtocol:
  void OnResult(int id, const base::DictValue& result) override {
    switch (id) {
      case kSession:
        conversation_ = GetText(result, "sessionId");
        // It's in the agent without tools only if it has read its settings.
        if (GetText(FindOption(result, "mode"), "currentValue") != "munkin") {
          AddError("", AgentEvent::Type::kNotIsolated);
          return;
        }
        ReadModels(result, /*is_own=*/true);
        Choose(kModel);
        break;
      case kModel:
        // The efforts are now the ones of this model.
        ReadModels(result, /*is_own=*/false);
        Choose(kEffort);
        break;
      case kEffort:
        SetReady();
        break;
      case kPrompt:
        AddDone();
        break;
    }
  }
  void OnFailure(int id, std::string_view error) override { AddError(error); }
  void OnNotification(std::string_view method,
                      const base::DictValue& params) override {
    if (method == "session/update" &&
        GetText(params, "update.sessionUpdate") == "agent_message_chunk") {
      AddText(GetText(params, "update.content.text"));
    }
  }

  static const base::DictValue& FindOption(const base::DictValue& result,
                                           std::string_view id) {
    static const base::NoDestructor<base::DictValue> kEmpty;
    for (const base::Value& option : GetList(result, "configOptions")) {
      if (option.is_dict() && GetText(option.GetDict(), "id") == id) {
        return option.GetDict();
      }
    }
    return *kEmpty;
  }

  // `is_own` is whether the model in use is the one that the program uses on
  // its own.
  void ReadModels(const base::DictValue& result, bool is_own) {
    // It only tells the efforts of the model in use.
    const base::DictValue& models = FindOption(result, "model");
    std::vector<std::string> efforts;
    for (const base::Value& option :
         GetList(FindOption(result, "effort"), "options")) {
      if (option.is_dict() && GetText(option.GetDict(), "value") != "default") {
        efforts.emplace_back(GetText(option.GetDict(), "value"));
      }
    }
    for (const base::Value& option : GetList(models, "options")) {
      if (!option.is_dict()) {
        continue;
      }
      AgentModel model;
      model.id = GetText(option.GetDict(), "value");
      model.name = GetText(option.GetDict(), "name");
      if (model.id == GetText(models, "currentValue")) {
        model.efforts = efforts;
        if (is_own) {
          AgentModel own = model;
          own.id.clear();
          AddModel(models_, std::move(own));
        }
      }
      AddModel(models_, std::move(model));
    }
  }

  // Chooses the model or the effort, or goes on if there's nothing to choose.
  void Choose(RequestId id) {
    const std::string& value = id == kModel ? choice_.model : choice_.effort;
    if (!IsSafeId(value) || (id == kEffort && only_models_)) {
      OnResult(id, base::DictValue());
      return;
    }
    Request(id, "session/set_config_option",
            base::DictValue()
                .Set("sessionId", conversation_)
                .Set("configId", id == kModel ? "model" : "effort")
                .Set("value", value));
  }

  const AgentChoice choice_;
  const base::FilePath directory_;
  bool only_models_ = false;
};

// Antigravity, with its own format.
class AntigravityProtocol : public AgentProtocol {
 public:
  // AgentProtocol:
  void Start(bool only_models) override { SetReady(); }

 private:
  // AgentProtocol:
  void Send(const std::string& text) override {
    Write(base::DictValue()
              .Set("event", "user")
              .Set("message", base::DictValue().Set("content", text)));
  }
  void OnMessage(const base::DictValue& message) override {
    const std::string_view event = GetText(message, "event");
    if (event == "init") {
      conversation_ = GetText(message, "conversation_id");
      // They tell that it has read its agent and its settings.
      if (GetText(message, "init.agent") != "munkin" ||
          GetText(message, "init.permission_mode") != "strict") {
        AddError("", AgentEvent::Type::kNotIsolated);
      }
    } else if (event == "step_update" &&
               GetText(message, "step_update.step_type") == "agent_response") {
      AddText(GetText(message, "step_update.text_delta"));
    } else if (event == "result") {
      if (GetText(message, "result.status") == "SUCCESS") {
        AddDone();
      } else {
        const std::string_view error = GetText(message, "result.error");
        AddError(error.empty() ? GetText(message, "result.response") : error);
      }
    }
  }
};

}  // namespace

AgentModel::AgentModel() = default;
AgentModel::AgentModel(const AgentModel&) = default;
AgentModel::AgentModel(AgentModel&&) = default;
AgentModel& AgentModel::operator=(const AgentModel&) = default;
AgentModel& AgentModel::operator=(AgentModel&&) = default;
AgentModel::~AgentModel() = default;

// static
std::unique_ptr<AgentProtocol> AgentProtocol::Create(
    const AgentChoice& choice,
    const base::FilePath& directory,
    const std::string& instructions) {
  switch (choice.program) {
    case AgentProgram::kClaude:
      return std::make_unique<ClaudeProtocol>();
    case AgentProgram::kCodex:
      return std::make_unique<CodexProtocol>(choice, directory, instructions);
    case AgentProgram::kAntigravity:
      return std::make_unique<AntigravityProtocol>();
    case AgentProgram::kOpenCode:
      return std::make_unique<AcpProtocol>(choice, directory);
  }
  NOTREACHED();
}

AgentProtocol::AgentProtocol() = default;
AgentProtocol::~AgentProtocol() = default;

void AgentProtocol::Ask(const std::string& text) {
  has_text_ = false;
  needs_break_ = false;
  if (is_ready_) {
    Send(text);
  } else {
    waiting_.push_back(text);
  }
}

void AgentProtocol::Read(std::string_view line) {
  // Some of them also write notes for people.
  const std::optional<base::DictValue> message =
      base::JSONReader::ReadDict(line, base::JSON_PARSE_RFC);
  if (message) {
    OnMessage(*message);
  }
}

std::vector<std::string> AgentProtocol::TakeLines() {
  return std::exchange(lines_, {});
}

std::vector<AgentModel> AgentProtocol::TakeModels() {
  return std::exchange(models_, {});
}

std::vector<AgentEvent> AgentProtocol::TakeEvents() {
  return std::exchange(events_, {});
}

void AgentProtocol::SetReady() {
  is_ready_ = true;
  for (const std::string& text : std::exchange(waiting_, {})) {
    Send(text);
  }
}

void AgentProtocol::Write(base::DictValue message) {
  lines_.push_back(base::WriteJson(message).value_or(std::string()));
}

void AgentProtocol::AddText(std::string_view text) {
  if (text.empty()) {
    return;
  }
  const bool needs_break = std::exchange(needs_break_, false);
  events_.emplace_back(AgentEvent::Type::kText,
                       base::StrCat({needs_break ? "\n\n" : "", text}));
  has_text_ = true;
}

void AgentProtocol::StartParagraph() {
  needs_break_ = has_text_;
}

void AgentProtocol::AddDone() {
  events_.emplace_back(AgentEvent::Type::kDone, std::string());
}

void AgentProtocol::AddError(std::string_view text, AgentEvent::Type type) {
  events_.emplace_back(type, std::string(text));
}

void MergeModels(std::vector<AgentModel>& known,
                 std::vector<AgentModel> models) {
  if (models.empty()) {
    return;
  }
  for (const AgentModel& old : known) {
    const auto same = std::ranges::find(models, old.id, &AgentModel::id);
    if (same != models.end()) {
      if (same->efforts.empty()) {
        same->efforts = old.efforts;
      }
    } else if (old.id.empty()) {
      models.insert(models.begin(), old);
    }
  }
  known = std::move(models);
}

std::vector<AgentModel> ParseModelList(const std::vector<std::string>& lines) {
  std::vector<AgentModel> models;
  for (const std::string& line : lines) {
    const auto parts = base::SplitStringOnce(line, '\t');
    if (!parts) {
      continue;
    }
    AgentModel model;
    model.id = base::TrimWhitespaceASCII(parts->first, base::TRIM_ALL);
    model.name = base::TrimWhitespaceASCII(parts->second, base::TRIM_ALL);
    const auto id = base::RSplitStringOnce(model.id, '-');
    const auto name = base::RSplitStringOnce(model.name, '(');
    if (id && name &&
        base::EqualsCaseInsensitiveASCII(base::StrCat({id->second, ")"}),
                                         name->second)) {
      const std::string effort(id->second);
      model.name = base::TrimWhitespaceASCII(name->first, base::TRIM_ALL);
      model.id = std::string(id->first);
      const auto same = std::ranges::find(models, model.id, &AgentModel::id);
      if (same != models.end()) {
        same->efforts.push_back(effort);
        if (effort == "medium") {
          same->default_effort = effort;
        }
        continue;
      }
      model.efforts.push_back(effort);
      model.default_effort = effort;
    }
    AddModel(models, std::move(model));
  }
  constexpr auto kOrder = std::to_array<std::string_view>(
      {"none", "low", "medium", "high", "xhigh", "max"});
  for (AgentModel& model : models) {
    std::ranges::stable_sort(model.efforts, {}, [&](const std::string& effort) {
      return std::ranges::find(kOrder, effort) - kOrder.begin();
    });
  }
  return models;
}

}  // namespace munkin
