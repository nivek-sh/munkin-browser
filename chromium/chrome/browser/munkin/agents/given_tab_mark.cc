// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/given_tab_mark.h"

#include <memory>

#include "base/supports_user_data.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

namespace {

class Mark : public base::SupportsUserData::Data {
 public:
  static constexpr char kKey[] = "munkin.given_tab";

  explicit Mark(const std::u16string& holder) : holder(holder) {}

  const std::u16string holder;
};

}  // namespace

void MarkAsGivenTab(content::WebContents* contents,
                    const std::u16string& holder) {
  contents->SetUserData(Mark::kKey, std::make_unique<Mark>(holder));
}

std::u16string GetGivenTabHolder(content::WebContents* contents) {
  const auto* const mark =
      contents ? static_cast<const Mark*>(contents->GetUserData(Mark::kKey))
               : nullptr;
  return mark ? mark->holder : std::u16string();
}

}  // namespace munkin
