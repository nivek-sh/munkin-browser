// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_protocol.h"

#include <algorithm>
#include <optional>
#include <set>
#include <utility>

#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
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
  if (!std::ranges::contains(model.efforts, model.default_effort)) {
    model.default_effort.clear();
  }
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
    only_models_ = only_models;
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
          // Without its effort, that the settings of the person may change.
          AgentModel own = model;
          own.id.clear();
          AddModel(listed_models_, std::move(own));
        }
        model.default_effort = GetText(*dict, "defaultReasoningEffort");
        AddModel(listed_models_, std::move(model));
      }
      const std::string_view next = GetText(result, "nextCursor");
      if (!next.empty() && ++pages_ < kMaxPages) {
        Request(kModels, "model/list", base::DictValue().Set("cursor", next));
      } else {
        SetModels();
      }
    }
  }
  void OnFailure(int id, std::string_view error) override {
    if (id == kModels) {
      SetModels();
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

  void SetModels() {
    models_ = std::move(listed_models_);
    if (only_models_) {
      SetReady();
    }
  }

  const AgentChoice choice_;
  const base::FilePath directory_;
  const std::string instructions_;
  bool only_models_ = false;
  // The ones of the pages of the list that have arrived.
  std::vector<AgentModel> listed_models_;
  int pages_ = 0;
};

// The Agent Client Protocol. OpenCode speaks it, and Antigravity uses it to
// tell its models.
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
    kListedModel,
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
        // Antigravity doesn't tell it, but nobody asks it anything here.
        if (choice_.program == AgentProgram::kOpenCode &&
            GetText(FindOption(result, "id", "mode"), "currentValue") !=
                "munkin") {
          AddError("", AgentEvent::Type::kNotIsolated);
          return;
        }
        if (only_models_) {
          ReadModels(result, /*is_own=*/true);
          for (const AgentModel& model : models_) {
            // The efforts of the one in use are already known.
            if (!model.id.empty() && model.efforts.empty()) {
              unlisted_.push_back(model.id);
            }
          }
          ListNextModel();
        } else {
          Choose(kModel);
        }
        break;
      case kListedModel:
        ReadModels(result, /*is_own=*/false);
        ListNextModel();
        break;
      case kModel:
        // The efforts depend on the model.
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
  void OnFailure(int id, std::string_view error) override {
    if (id == kListedModel) {
      ListNextModel();
    } else {
      AddError(error);
    }
  }
  void OnNotification(std::string_view method,
                      const base::DictValue& params) override {
    if (method == "session/update" &&
        GetText(params, "update.sessionUpdate") == "agent_message_chunk") {
      AddText(GetText(params, "update.content.text"));
    }
  }

  static const base::DictValue& FindOption(const base::DictValue& result,
                                           std::string_view key,
                                           std::string_view value) {
    static const base::NoDestructor<base::DictValue> kEmpty;
    for (const base::Value& option : GetList(result, "configOptions")) {
      if (option.is_dict() && GetText(option.GetDict(), key) == value) {
        return option.GetDict();
      }
    }
    return *kEmpty;
  }

  // `is_own` is whether the model in use is the one that the program uses on
  // its own.
  void ReadModels(const base::DictValue& result, bool is_own) {
    // It only tells the efforts of the model in use.
    const base::DictValue& models = FindOption(result, "id", "model");
    // Each program gives it another id.
    const base::DictValue& levels =
        FindOption(result, "category", "thought_level");
    constexpr std::string_view kNone = "default";
    std::vector<std::string> efforts;
    for (const base::Value& option : GetList(levels, "options")) {
      if (option.is_dict() && GetText(option.GetDict(), "value") != kNone) {
        efforts.emplace_back(GetText(option.GetDict(), "value"));
      }
    }
    const std::string_view effort = GetText(levels, "currentValue");
    for (const base::Value& option : GetList(models, "options")) {
      if (!option.is_dict()) {
        continue;
      }
      AgentModel model;
      model.id = GetText(option.GetDict(), "value");
      model.name = GetText(option.GetDict(), "name");
      if (model.id == GetText(models, "currentValue")) {
        model.efforts = efforts;
        if (effort != kNone) {
          model.default_effort = effort;
        }
        if (is_own) {
          AgentModel own = model;
          own.id.clear();
          AddModel(models_, std::move(own));
        }
      }
      AddModel(models_, std::move(model));
    }
  }

  // Uses each model for a moment, to know its efforts.
  void ListNextModel() {
    if (unlisted_.empty()) {
      SetReady();
      return;
    }
    const std::string model = std::move(unlisted_.back());
    unlisted_.pop_back();
    SetOption(kListedModel, "model", model);
  }

  // Chooses the model or the effort, or goes on if there's nothing to choose.
  void Choose(RequestId id) {
    const std::string& value = id == kModel ? choice_.model : choice_.effort;
    if (IsSafeId(value)) {
      SetOption(id, id == kModel ? "model" : "effort", value);
    } else {
      OnResult(id, base::DictValue());
    }
  }

  void SetOption(RequestId id,
                 std::string_view option,
                 const std::string& value) {
    Request(id, "session/set_config_option",
            base::DictValue()
                .Set("sessionId", conversation_)
                .Set("configId", option)
                .Set("value", value));
  }

  const AgentChoice choice_;
  const base::FilePath directory_;
  bool only_models_ = false;
  // The models whose efforts aren't known yet.
  std::vector<std::string> unlisted_;
};

// What the server of OpenCode tells about its models. It's not a conversation.
class OpenCodeModelsProtocol : public AgentProtocol {
 public:
  // AgentProtocol:
  void Start(bool only_models) override {}

 private:
  static std::string GetId(const base::DictValue& model) {
    return base::StrCat(
        {GetText(model, "providerID"), "/", GetText(model, "id")});
  }

  // AgentProtocol:
  void Send(const std::string& text) override {}
  void OnMessage(const base::DictValue& message) override {
    if (const base::DictValue* const own = message.FindDict("data")) {
      own_model_ = GetId(*own);
      return;
    }
    // While it doesn't use any it's still starting, and the list has models
    // that the person can't use.
    if (own_model_.empty()) {
      return;
    }
    const base::ListValue& list = GetList(message, "data");
    std::set<std::string_view> providers;
    for (const base::Value& item : list) {
      if (item.is_dict()) {
        providers.insert(GetText(item.GetDict(), "providerID"));
      }
    }
    for (const base::Value& item : list) {
      if (!item.is_dict() ||
          !item.GetDict().FindBool("enabled").value_or(true)) {
        continue;
      }
      const base::DictValue& dict = item.GetDict();
      AgentModel model;
      model.id = GetId(dict);
      model.name = GetText(dict, "name");
      // Several of them can have the same model.
      if (providers.size() > 1 && !model.name.empty()) {
        base::StrAppend(&model.name, {" (", GetText(dict, "providerID"), ")"});
      }
      for (const base::Value& variant : GetList(dict, "variants")) {
        if (variant.is_dict()) {
          model.efforts.emplace_back(GetText(variant.GetDict(), "id"));
        }
      }
      if (model.id == own_model_) {
        AgentModel own = model;
        own.id.clear();
        AddModel(models_, std::move(own));
      }
      AddModel(models_, std::move(model));
    }
    if (!models_.empty()) {
      SetReady();
    }
  }

  // The one that it uses on its own.
  std::string own_model_;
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
std::vector<AgentModel> AgentModel::FromList(const base::ListValue& list) {
  std::vector<AgentModel> models;
  for (const base::Value& item : list) {
    if (!item.is_dict()) {
      continue;
    }
    const base::DictValue& dict = item.GetDict();
    AgentModel model;
    model.id = GetText(dict, "id");
    model.name = GetText(dict, "name");
    for (const base::Value& effort : GetList(dict, "efforts")) {
      if (effort.is_string()) {
        model.efforts.push_back(effort.GetString());
      }
    }
    model.default_effort = GetText(dict, "defaultEffort");
    AddModel(models, std::move(model));
  }
  return models;
}

base::DictValue AgentModel::ToValue() const {
  base::ListValue effort_list;
  for (const std::string& effort : efforts) {
    effort_list.Append(effort);
  }
  return base::DictValue()
      .Set("id", id)
      .Set("name", name)
      .Set("efforts", std::move(effort_list))
      .Set("defaultEffort", default_effort);
}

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

// static
std::unique_ptr<AgentProtocol> AgentProtocol::CreateForModels(
    AgentProgram program,
    const base::FilePath& directory,
    const std::string& instructions) {
  const AgentChoice choice = {.program = program};
  if (program == AgentProgram::kAntigravity) {
    return std::make_unique<AcpProtocol>(choice, directory);
  }
  if (program == AgentProgram::kOpenCode) {
    return std::make_unique<OpenCodeModelsProtocol>();
  }
  return Create(choice, directory, instructions);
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
        same->default_effort = old.default_effort;
      }
    } else if (old.id.empty()) {
      models.insert(models.begin(), old);
    }
  }
  known = std::move(models);
}

}  // namespace munkin
