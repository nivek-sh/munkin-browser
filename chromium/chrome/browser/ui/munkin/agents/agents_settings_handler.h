// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_SETTINGS_HANDLER_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_SETTINGS_HANDLER_H_

#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "components/prefs/pref_change_registrar.h"
#include "content/public/browser/web_ui_message_handler.h"
#include "ui/shell_dialogs/select_file_dialog.h"

namespace munkin {

class AgentsService;
struct AgentModel;

// Does what the page of the settings about agents asks for. The page has a copy
// of everything, and gets it again after each change.
class AgentsSettingsHandler : public content::WebUIMessageHandler,
                              public ui::SelectFileDialog::Listener {
 public:
  explicit AgentsSettingsHandler(AgentsService* service);
  AgentsSettingsHandler(const AgentsSettingsHandler&) = delete;
  AgentsSettingsHandler& operator=(const AgentsSettingsHandler&) = delete;
  ~AgentsSettingsHandler() override;

 private:
  // content::WebUIMessageHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

  // ui::SelectFileDialog::Listener:
  void FileSelected(const ui::SelectedFileInfo& file, int index) override;
  void FileSelectionCanceled() override;

  // Each one has the id of the callback of the page first.
  void GetState(const base::ListValue& args);
  void SetOn(const base::ListValue& args);
  void SaveProfile(const base::ListValue& args);
  void RemoveProfile(const base::ListValue& args);
  void ParseSites(const base::ListValue& args);
  void SetBlockedSites(const base::ListValue& args);
  void SetLastWindow(const base::ListValue& args);
  void SelectFile(const base::ListValue& args);
  void GetModels(const base::ListValue& args);
  void ConnectProgram(const base::ListValue& args);
  void EditProgram(const base::ListValue& args);
  void RemoveProgram(const base::ListValue& args);
  void SetMaxAgents(const base::ListValue& args);
  void SetDaysToKeep(const base::ListValue& args);
  void SetStopShortcut(const base::ListValue& args);
  void SetIsTypingShortcut(const base::ListValue& args);

  // While it is, the shortcuts of the whole computer don't do anything.
  void SetTypingShortcut(bool is_typing);
  void OnModels(const std::string& callback,
                const std::vector<AgentModel>& models);
  void OnBridgeAdded(const std::string& callback,
                     const std::string& command,
                     bool was_added);
  void EndSelection(base::DictValue result);

  base::DictValue Describe() const;

  // It's one of the profile, which the page belongs to.
  const raw_ref<AgentsService> service_;
  base::CallbackListSubscription subscription_;
  PrefChangeRegistrar local_state_;
  scoped_refptr<ui::SelectFileDialog> dialog_;
  std::string dialog_callback_;
  bool is_typing_shortcut_ = false;
  base::WeakPtrFactory<AgentsSettingsHandler> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_AGENTS_SETTINGS_HANDLER_H_
