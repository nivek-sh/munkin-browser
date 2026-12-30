// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_MUNKIN_MCP_TOOLS_H_
#define CHROME_MUNKIN_MCP_TOOLS_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/memory/raw_span.h"
#include "base/values.h"

namespace munkin {

struct ToolParameter {
  enum class Type { kString, kInteger, kBoolean };

  std::string_view name;
  Type type = Type::kString;
  bool is_required = false;
  // Only for numbers.
  int min = 0;
  int max = 0;
  // The only texts that it can be, or empty if it can be any.
  base::raw_span<const std::string_view> choices;
  std::string_view description;
};

struct Tool {
  std::string_view name;
  // For people.
  std::string_view title;
  // For the AI, like the ones of the parameters.
  std::string_view description;
  base::raw_span<const ToolParameter> parameters;
  // Whether it doesn't change anything.
  bool is_read_only = true;
};

// The tools that the browser has. They're here, and not in the browser, so that
// programs know them even if it isn't open.
base::span<const Tool> GetTools();
const Tool* FindTool(std::string_view name);

// What the AI has to know about all of them.
std::string_view GetToolInstructions();

// Returns `tool` as programs expect it.
base::DictValue DescribeTool(const Tool& tool);

// Returns what's wrong with `arguments`, for the AI, or no value if they are
// right for `tool`.
std::optional<std::string> CheckArguments(const Tool& tool,
                                          const base::DictValue& arguments);

}  // namespace munkin

#endif  // CHROME_MUNKIN_MCP_TOOLS_H_
