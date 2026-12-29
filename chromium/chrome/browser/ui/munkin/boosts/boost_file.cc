// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_file.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "chrome/browser/ui/munkin/spaces/site_rules.h"

namespace munkin {

namespace {

// The version of the format, which is also what tells these files apart.
constexpr char kFormatKey[] = "munkin_boost";
constexpr int kFormat = 1;
constexpr char kSiteKey[] = "site";

constexpr size_t kMaxFileSize = 512 * 1024;

}  // namespace

std::string BoostToJson(const SharedBoost& shared) {
  base::DictValue value = shared.boost.ToValue();
  value.Set(kFormatKey, kFormat);
  value.Set(kSiteKey, shared.site);
  return base::WriteJsonWithOptions(value,
                                    base::JSONWriter::OPTIONS_PRETTY_PRINT)
      .value_or(std::string());
}

std::optional<SharedBoost> BoostFromJson(std::string_view json) {
  const std::optional<base::DictValue> value =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!value || value->FindInt(kFormatKey) != kFormat) {
    return std::nullopt;
  }
  const std::string* const site_text = value->FindString(kSiteKey);
  const std::optional<std::string> site =
      site_text ? ParseSite(base::UTF8ToUTF16(*site_text)) : std::nullopt;
  if (!site || site->find('/') != std::string::npos) {
    return std::nullopt;
  }
  SharedBoost shared = {.site = *site, .boost = Boost::FromValue(*value)};
  shared.boost.is_on = true;
  if (CanLoadThings(shared.boost.css)) {
    shared.boost.css.clear();
    shared.is_cut = true;
  }
  return shared;
}

bool WriteBoost(const base::FilePath& path, const SharedBoost& shared) {
  return base::ImportantFileWriter::WriteFileAtomically(path,
                                                        BoostToJson(shared));
}

std::optional<SharedBoost> ReadBoost(const base::FilePath& path) {
  std::string json;
  if (!base::ReadFileToStringWithMaxSize(path, &json, kMaxFileSize)) {
    return std::nullopt;
  }
  return BoostFromJson(json);
}

}  // namespace munkin
