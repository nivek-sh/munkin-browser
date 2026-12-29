// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSIONS_MENU_H_
#define CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSIONS_MENU_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "ui/menus/simple_menu_model.h"

class BrowserWindowInterface;

namespace munkin {

class SessionsService;
enum class SessionError;
struct SessionInfo;

// The commands of the sessions menu, which can't be used by anything else in
// the app menu that it's in. The first one is for the item that opens it.
inline constexpr int kSessionsMenuCommand = 54100;
inline constexpr int kLastSessionsCommand = 56300;

// The menu to save, open and manage sessions.
class SessionsMenu : public ui::SimpleMenuModel,
                     public ui::SimpleMenuModel::Delegate {
 public:
  // Returns null for the windows of incognito and guest profiles, and when
  // sessions are off.
  static std::unique_ptr<SessionsMenu> MaybeCreate(
      BrowserWindowInterface* browser);

  SessionsMenu(BrowserWindowInterface* browser, SessionsService* service);
  ~SessionsMenu() override;

 private:
  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override;
  bool IsCommandIdChecked(int command_id) const override;

  void AddSession(const SessionInfo& session);
  void AddCopies();

  // Returns the command that runs `action`.
  int AddAction(base::RepeatingClosure action);
  void AddActionItem(ui::SimpleMenuModel& menu,
                     int label,
                     base::RepeatingClosure action);
  // Adds an item to this menu that opens the one it returns.
  ui::SimpleMenuModel& AddMenu(const std::u16string& label);

  // Returns what to run when something that can fail is done.
  base::OnceCallback<void(bool)> ShowErrorUnless(SessionError error) const;

  void Save();
  void Import();
  void Open(const SessionInfo& session);
  void Replace(const SessionInfo& session);
  void Rename(const SessionInfo& session);
  void Export(const SessionInfo& session);
  void Delete(const SessionInfo& session);
  void ToggleCopies();
  void DeleteCopies();

  const raw_ref<BrowserWindowInterface> browser_;
  const base::WeakPtr<SessionsService> service_;
  // What each command does, from the first one after kSessionsMenuCommand.
  std::vector<base::RepeatingClosure> actions_;
  std::vector<std::unique_ptr<ui::SimpleMenuModel>> menus_;
  int toggle_copies_command_ = 0;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSIONS_MENU_H_
