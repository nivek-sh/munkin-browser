// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/archive_store.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/base64.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/json/values_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "ui/gfx/codec/png_codec.h"

namespace munkin {

namespace {

// The version of the format.
constexpr char kFormatKey[] = "munkin_archive";
constexpr int kFormat = 1;

constexpr base::FilePath::CharType kExtension[] = FILE_PATH_LITERAL(".json");
constexpr base::FilePath::CharType kPattern[] = FILE_PATH_LITERAL("*.json");

// Far more than what a group with hundreds of tabs needs.
constexpr size_t kMaxFileSize = 64 * 1024 * 1024;

std::optional<base::DictValue> ReadValue(const base::FilePath& path) {
  std::string json;
  if (!base::ReadFileToStringWithMaxSize(path, &json, kMaxFileSize)) {
    return std::nullopt;
  }
  std::optional<base::DictValue> value =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!value || value->FindInt(kFormatKey) != kFormat) {
    return std::nullopt;
  }
  return value;
}

bool WriteValue(const base::FilePath& path, const base::DictValue& value) {
  const std::optional<std::string> json = base::WriteJson(value);
  return json && base::ImportantFileWriter::WriteFileAtomically(path, *json);
}

base::DictValue ItemToValue(const ArchivedItem& item) {
  auto value = base::DictValue()
                   .Set(kFormatKey, kFormat)
                   .Set("archived", base::TimeToValue(item.archived))
                   .Set("last_used", base::TimeToValue(item.last_used))
                   .Set("space", item.space)
                   .Set("title", item.title)
                   .Set("url", item.url.spec());
  if (item.type != ArchivedItem::Type::kTab) {
    value.Set("type",
              item.type == ArchivedItem::Type::kGroup ? "group" : "split");
  }
  if (!item.icon.isNull()) {
    if (const auto png = gfx::PNGCodec::EncodeBGRASkBitmap(
            item.icon, /*discard_transparency=*/false)) {
      value.Set("icon", base::Base64Encode(*png));
    }
  }
  return value;
}

std::optional<ArchivedItem> ItemFromValue(const base::DictValue& value) {
  const base::DictValue* const window = value.FindDict("window");
  const base::ListValue* const tabs =
      window ? window->FindList("tabs") : nullptr;
  if (!tabs || tabs->empty()) {
    return std::nullopt;
  }
  ArchivedItem item;
  item.tabs = static_cast<int>(tabs->size());
  item.archived =
      base::ValueToTime(value.Find("archived")).value_or(base::Time());
  item.last_used =
      base::ValueToTime(value.Find("last_used")).value_or(item.archived);
  if (const std::string* const space = value.FindString("space")) {
    item.space = *space;
  }
  if (const std::string* const title = value.FindString("title")) {
    item.title = base::UTF8ToUTF16(*title);
  }
  if (const std::string* const url = value.FindString("url")) {
    item.url = GURL(*url);
  }
  if (const std::string* const type = value.FindString("type")) {
    item.type = *type == "group" ? ArchivedItem::Type::kGroup
                                 : ArchivedItem::Type::kSplit;
  }
  if (const std::string* const icon = value.FindString("icon")) {
    if (const auto png = base::Base64Decode(*icon)) {
      item.icon = gfx::PNGCodec::Decode(*png);
    }
  }
  return item;
}

}  // namespace

ArchivedItem::ArchivedItem() = default;
ArchivedItem::ArchivedItem(const ArchivedItem&) = default;
ArchivedItem::ArchivedItem(ArchivedItem&&) = default;
ArchivedItem& ArchivedItem::operator=(const ArchivedItem&) = default;
ArchivedItem& ArchivedItem::operator=(ArchivedItem&&) = default;
ArchivedItem::~ArchivedItem() = default;

ArchiveStore::ArchiveStore(const base::FilePath& directory)
    : directory_(directory) {}

ArchiveStore::~ArchiveStore() = default;

std::vector<ArchivedItem> ArchiveStore::List() {
  std::vector<ArchivedItem> items;
  base::FileEnumerator files(directory_, /*recursive=*/false,
                             base::FileEnumerator::FILES, kPattern);
  for (base::FilePath path = files.Next(); !path.empty(); path = files.Next()) {
    const std::optional<base::DictValue> value = ReadValue(path);
    std::optional<ArchivedItem> item =
        value ? ItemFromValue(*value) : std::nullopt;
    if (item) {
      item->id = path.BaseName().RemoveExtension().MaybeAsASCII();
      items.push_back(*std::move(item));
    }
  }
  std::ranges::sort(items, std::ranges::greater(), &ArchivedItem::archived);
  return items;
}

bool ArchiveStore::Write(const ArchivedItem& item, SavedWindow window) {
  return base::CreateDirectory(directory_) &&
         WriteValue(
             GetPath(item.id),
             ItemToValue(item).Set(
                 "window", WindowToValue(window, SessionFileUse::kProfile)));
}

std::optional<SavedWindow> ArchiveStore::Read(const std::string& id) {
  const std::optional<base::DictValue> value = ReadValue(GetPath(id));
  const base::DictValue* const window =
      value ? value->FindDict("window") : nullptr;
  return window ? WindowFromValue(*window, SessionFileUse::kProfile)
                : std::nullopt;
}

void ArchiveStore::Delete(const std::string& id) {
  base::DeleteFile(GetPath(id));
}

void ArchiveStore::SetSpace(const std::string& id, const std::string& space) {
  if (std::optional<base::DictValue> value = ReadValue(GetPath(id))) {
    value->Set("space", space);
    WriteValue(GetPath(id), *value);
  }
}

base::FilePath ArchiveStore::GetPath(const std::string& id) const {
  return directory_.AppendASCII(id).AddExtension(kExtension);
}

}  // namespace munkin
