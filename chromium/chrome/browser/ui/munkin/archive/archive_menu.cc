// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/archive_menu.h"

#include <array>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/archive/archive_icon.h"
#include "chrome/browser/ui/munkin/archive/archive_prefs.h"
#include "chrome/browser/ui/munkin/archive/archive_service.h"
#include "chrome/grit/generated_resources.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/prefs/pref_service.h"
#include "components/url_formatter/url_formatter.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/window_open_disposition.h"
#include "ui/base/window_open_disposition_utils.h"

namespace munkin {

namespace {

// They can't be used by anything else in the menus that this one goes in.
enum Command {
  kLimitMenu = 34800,
  kDeleteAll,
  kFirstLimit,
  kFirstItem = 34810
};

constexpr size_t kMaxItems = 15;

struct Limit {
  int days;
  int label;
};
constexpr auto kLimits =
    std::to_array<Limit>({{1, IDS_MUNKIN_ARCHIVE_AFTER_DAY},
                          {7, IDS_MUNKIN_ARCHIVE_AFTER_WEEK},
                          {30, IDS_MUNKIN_ARCHIVE_AFTER_MONTH},
                          {0, IDS_MUNKIN_ARCHIVE_AFTER_NEVER}});
constexpr int kLimitsGroup = 1;

}  // namespace

std::u16string GetArchivedItemName(const ArchivedItem& item) {
  if (item.type == ArchivedItem::Type::kGroup) {
    const std::u16string tabs =
        l10n_util::GetPluralStringFUTF16(IDS_MUNKIN_SESSIONS_TABS, item.tabs);
    return item.title.empty() ? tabs
                              : l10n_util::GetStringFUTF16(
                                    IDS_MUNKIN_ARCHIVE_GROUP, item.title, tabs);
  }
  return item.title.empty() ? url_formatter::FormatUrl(item.url) : item.title;
}

ArchiveMenu::ArchiveMenu(BrowserWindowInterface* browser,
                         ArchiveService* service,
                         std::string space,
                         Items items)
    : ui::SimpleMenuModel(this),
      browser_(*browser),
      service_(service->GetWeakPtr()),
      space_(std::move(space)) {
  if (items == Items::kShown) {
    for (const ArchivedItem* const item : service->GetItems(space_)) {
      if (ids_.size() == kMaxItems) {
        break;
      }
      AddItemWithIcon(kFirstItem + ids_.size(), GetArchivedItemName(*item),
                      GetArchivedItemIcon(*item));
      SetMayHaveMnemonicsAt(GetItemCount() - 1, false);
      ids_.push_back(item->id);
    }
    AddSeparator(ui::NORMAL_SEPARATOR);
  }
  for (size_t i = 0; i < kLimits.size(); ++i) {
    limit_menu_.AddRadioItemWithStringId(kFirstLimit + i, kLimits[i].label,
                                         kLimitsGroup);
  }
  AddSubMenuWithStringId(kLimitMenu, IDS_MUNKIN_ARCHIVE_AFTER, &limit_menu_);
  AddItemWithStringId(kDeleteAll, IDS_MUNKIN_ARCHIVE_DELETE_ALL);
}

ArchiveMenu::~ArchiveMenu() = default;

void ArchiveMenu::ExecuteCommand(int command_id, int event_flags) {
  if (!service_) {
    return;
  }
  if (command_id >= kFirstItem) {
    const bool in_background = ui::DispositionFromEventFlags(event_flags) ==
                               WindowOpenDisposition::kNewBackgroundTab;
    service_->Open(ids_[command_id - kFirstItem], &browser_.get(),
                   in_background ? ArchiveService::Show::kInBackground
                                 : ArchiveService::Show::kNow);
    return;
  }
  if (command_id >= kFirstLimit) {
    browser_->GetProfile()->GetPrefs()->SetInteger(
        kArchiveAfterPref, kLimits[command_id - kFirstLimit].days);
    return;
  }
  const int count = static_cast<int>(service_->GetItems(space_).size());
  constrained_window::ShowBrowserModal(
      ui::DialogModel::Builder()
          .SetInternalName("MunkinArchiveConfirmation")
          .SetTitle(l10n_util::GetPluralStringFUTF16(
              IDS_MUNKIN_ARCHIVE_DELETE_ALL_TITLE, count))
          .AddParagraph(ui::DialogModelLabel(IDS_MUNKIN_SESSIONS_DELETE_BODY))
          .AddOkButton(
              base::BindOnce(&ArchiveService::DeleteAll, service_, space_),
              ui::DialogModel::Button::Params().SetLabel(
                  l10n_util::GetStringUTF16(IDS_MUNKIN_SESSIONS_DELETE_BUTTON)))
          .AddCancelButton(base::DoNothing())
          .Build(),
      browser_->GetWindow()->GetNativeWindow());
}

bool ArchiveMenu::IsCommandIdChecked(int command_id) const {
  return command_id >= kFirstLimit && command_id < kFirstItem &&
         browser_->GetProfile()->GetPrefs()->GetInteger(kArchiveAfterPref) ==
             kLimits[command_id - kFirstLimit].days;
}

}  // namespace munkin
