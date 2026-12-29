// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme_file.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/values.h"

namespace munkin {

namespace {

// The version of the format, which is also what tells these files apart.
constexpr char kFormatKey[] = "munkin_theme";
constexpr int kFormat = 1;

// A theme takes much less.
constexpr size_t kMaxFileSize = 64 * 1024;

}  // namespace

std::string ThemeToJson(const Theme& theme) {
  base::DictValue value = theme.ToValue();
  value.Set(kFormatKey, kFormat);
  return base::WriteJsonWithOptions(value,
                                    base::JSONWriter::OPTIONS_PRETTY_PRINT)
      .value_or(std::string());
}

std::optional<Theme> ThemeFromJson(std::string_view json) {
  const std::optional<base::DictValue> value =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!value || value->FindInt(kFormatKey) != kFormat) {
    return std::nullopt;
  }
  return Theme::FromValue(*value);
}

bool WriteTheme(const base::FilePath& path, const Theme& theme) {
  return base::ImportantFileWriter::WriteFileAtomically(path,
                                                        ThemeToJson(theme));
}

std::optional<Theme> ReadTheme(const base::FilePath& path) {
  std::string json;
  if (!base::ReadFileToStringWithMaxSize(path, &json, kMaxFileSize)) {
    return std::nullopt;
  }
  return ThemeFromJson(json);
}

}  // namespace munkin
