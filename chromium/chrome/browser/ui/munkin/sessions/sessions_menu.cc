// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/sessions/sessions_menu.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/sessions/session_dialogs.h"
#include "chrome/browser/ui/munkin/sessions/sessions_service.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/text_elider.h"

namespace munkin {

namespace {

// The most sessions with a name that the commands are enough for.
constexpr int kMaxSessions = 250;

constexpr size_t kMaxNameLength = 50;

}  // namespace

// static
std::unique_ptr<SessionsMenu> SessionsMenu::MaybeCreate(
    BrowserWindowInterface* browser) {
  SessionsService* const service =
      SessionsServiceFactory::GetForProfile(browser->GetProfile());
  return service ? std::make_unique<SessionsMenu>(browser, service) : nullptr;
}

SessionsMenu::SessionsMenu(BrowserWindowInterface* browser,
                           SessionsService* service)
    : ui::SimpleMenuModel(this),
      browser_(*browser),
      service_(service->GetWeakPtr()) {
  AddActionItem(
      *this, IDS_MUNKIN_SESSIONS_SAVE,
      base::BindRepeating(&SessionsMenu::Save, base::Unretained(this)));
  AddActionItem(
      *this, IDS_MUNKIN_SESSIONS_IMPORT,
      base::BindRepeating(&SessionsMenu::Import, base::Unretained(this)));
  AddSeparator(ui::NORMAL_SEPARATOR);
  for (int count = 0; const SessionInfo& session : service->sessions()) {
    if (!session.is_automatic && count < kMaxSessions) {
      AddSession(session);
      ++count;
    }
  }
  AddSeparator(ui::NORMAL_SEPARATOR);
  AddCopies();
}

SessionsMenu::~SessionsMenu() = default;

void SessionsMenu::ExecuteCommand(int command_id, int event_flags) {
  const base::RepeatingClosure& action =
      actions_[command_id - kSessionsMenuCommand - 1];
  if (service_ && action) {
    action.Run();
  }
}

bool SessionsMenu::IsCommandIdChecked(int command_id) const {
  return command_id == toggle_copies_command_ && service_ &&
         service_->AreCopiesOn();
}

void SessionsMenu::AddSession(const SessionInfo& session) {
  const auto bind = [&](void (SessionsMenu::*method)(const SessionInfo&)) {
    return base::BindRepeating(method, base::Unretained(this), session);
  };
  ui::SimpleMenuModel& menu = AddMenu(
      gfx::TruncateString(session.name, kMaxNameLength, gfx::CHARACTER_BREAK));
  menu.AddTitle(GetSessionDetails(session));
  AddActionItem(menu, IDS_MUNKIN_SESSIONS_OPEN, bind(&SessionsMenu::Open));
  AddActionItem(menu, IDS_MUNKIN_SESSIONS_REPLACE,
                bind(&SessionsMenu::Replace));
  AddActionItem(menu, IDS_MUNKIN_SESSIONS_RENAME, bind(&SessionsMenu::Rename));
  AddActionItem(menu, IDS_MUNKIN_SESSIONS_EXPORT, bind(&SessionsMenu::Export));
  AddActionItem(menu, IDS_MUNKIN_SESSIONS_DELETE, bind(&SessionsMenu::Delete));
}

void SessionsMenu::AddCopies() {
  ui::SimpleMenuModel& menu =
      AddMenu(l10n_util::GetStringUTF16(IDS_MUNKIN_SESSIONS_COPIES));
  toggle_copies_command_ = AddAction(
      base::BindRepeating(&SessionsMenu::ToggleCopies, base::Unretained(this)));
  menu.AddCheckItemWithStringId(toggle_copies_command_,
                                IDS_MUNKIN_SESSIONS_MAKE_COPIES);
  if (!std::ranges::contains(service_->sessions(), true,
                             &SessionInfo::is_automatic)) {
    return;
  }
  AddActionItem(
      menu, IDS_MUNKIN_SESSIONS_DELETE_COPIES,
      base::BindRepeating(&SessionsMenu::DeleteCopies, base::Unretained(this)));
  menu.AddSeparator(ui::NORMAL_SEPARATOR);
  for (const SessionInfo& copy : service_->sessions()) {
    if (copy.is_automatic) {
      menu.AddItem(AddAction(base::BindRepeating(&SessionsMenu::Open,
                                                 base::Unretained(this), copy)),
                   GetSessionDetails(copy));
    }
  }
}

int SessionsMenu::AddAction(base::RepeatingClosure action) {
  actions_.push_back(std::move(action));
  const int command = kSessionsMenuCommand + static_cast<int>(actions_.size());
  CHECK_LE(command, kLastSessionsCommand);
  return command;
}

void SessionsMenu::AddActionItem(ui::SimpleMenuModel& menu,
                                 int label,
                                 base::RepeatingClosure action) {
  menu.AddItemWithStringId(AddAction(std::move(action)), label);
}

ui::SimpleMenuModel& SessionsMenu::AddMenu(const std::u16string& label) {
  menus_.push_back(std::make_unique<ui::SimpleMenuModel>(this));
  AddSubMenu(AddAction(base::RepeatingClosure()), label, menus_.back().get());
  SetMayHaveMnemonicsAt(GetItemCount() - 1, false);
  return *menus_.back();
}

base::OnceCallback<void(bool)> SessionsMenu::ShowErrorUnless(
    SessionError error) const {
  return base::BindOnce(&ShowSessionErrorUnless, browser_->GetWeakPtr(), error);
}

void SessionsMenu::Save() {
  ShowSaveSessionDialog(&browser_.get(),
                        base::BindOnce(
                            [](base::WeakPtr<SessionsService> service,
                               base::WeakPtr<BrowserWindowInterface> browser,
                               SessionsService::DoneCallback done,
                               const std::u16string& name, bool only_window) {
                              if (service && browser) {
                                service->Save(
                                    name, only_window ? browser.get() : nullptr,
                                    std::move(done));
                              }
                            },
                            service_, browser_->GetWeakPtr(),
                            ShowErrorUnless(SessionError::kSave)));
}

void SessionsMenu::Import() {
  auto on_imported = base::BindOnce(
      [](base::WeakPtr<SessionsService> service,
         base::WeakPtr<BrowserWindowInterface> browser,
         std::optional<SessionInfo> session) {
        ShowSessionErrorUnless(browser, SessionError::kImport,
                               session.has_value());
        if (session && browser) {
          ShowSessionImportedDialog(
              browser.get(), *session,
              base::BindOnce(&SessionsService::Open, service, session->path,
                             base::BindOnce(&ShowSessionErrorUnless, browser,
                                            SessionError::kOpen)));
        }
      },
      service_, browser_->GetWeakPtr());
  ChooseFileToImport(
      &browser_.get(),
      base::BindOnce(
          [](base::WeakPtr<SessionsService> service,
             base::OnceCallback<void(std::optional<SessionInfo>)> on_imported,
             const base::FilePath& source) {
            if (service) {
              service->Import(source, std::move(on_imported));
            }
          },
          service_, std::move(on_imported)));
}

void SessionsMenu::Open(const SessionInfo& session) {
  service_->Open(session.path, ShowErrorUnless(SessionError::kOpen));
}

void SessionsMenu::Replace(const SessionInfo& session) {
  ShowReplaceSessionDialog(
      &browser_.get(), session.name,
      base::BindOnce(&SessionsService::Replace, service_, session.path,
                     ShowErrorUnless(SessionError::kChange)));
}

void SessionsMenu::Rename(const SessionInfo& session) {
  ShowRenameSessionDialog(
      &browser_.get(), session.name,
      base::BindOnce(
          [](base::WeakPtr<SessionsService> service, const base::FilePath& path,
             SessionsService::DoneCallback done, const std::u16string& name) {
            if (service) {
              service->Rename(path, name, std::move(done));
            }
          },
          service_, session.path, ShowErrorUnless(SessionError::kChange)));
}

void SessionsMenu::Export(const SessionInfo& session) {
  ChooseFileToExport(
      &browser_.get(), session.name,
      base::BindOnce(
          [](base::WeakPtr<SessionsService> service, const base::FilePath& path,
             SessionsService::DoneCallback done, const base::FilePath& target) {
            if (service) {
              service->Export(path, target, std::move(done));
            }
          },
          service_, session.path, ShowErrorUnless(SessionError::kExport)));
}

void SessionsMenu::Delete(const SessionInfo& session) {
  ShowDeleteSessionDialog(
      &browser_.get(), session.name,
      base::BindOnce(&SessionsService::Delete, service_, session.path,
                     ShowErrorUnless(SessionError::kChange)));
}

void SessionsMenu::ToggleCopies() {
  service_->SetCopiesOn(!service_->AreCopiesOn());
}

void SessionsMenu::DeleteCopies() {
  ShowDeleteCopiesDialog(
      &browser_.get(),
      base::BindOnce(&SessionsService::DeleteCopies, service_));
}

}  // namespace munkin
