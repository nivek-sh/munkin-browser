// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/stop_shortcut.h"

#include <algorithm>

#include "chrome/browser/browser_process.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "ui/base/accelerators/command.h"

namespace munkin {

// static
StopShortcut& StopShortcut::Get() {
  static base::NoDestructor<StopShortcut> instance;
  return *instance;
}

// static
void StopShortcut::RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterStringPref(kStopShortcutPref, std::string());
}

StopShortcut::StopShortcut() = default;
StopShortcut::~StopShortcut() = default;

StopShortcut::Error StopShortcut::SetKeys(const std::string& keys) {
  PrefService* const prefs = g_browser_process->local_state();
  if (!keys.empty() && keys != prefs->GetString(kStopShortcutPref)) {
    const ui::Accelerator accelerator = ui::Command::StringToAccelerator(keys);
    // No other program gets them while there are agents. With less, it could be
    // the one to copy, or the one to type a letter.
    if (accelerator.IsEmpty() || !accelerator.IsShiftDown() ||
        accelerator.IsCtrlDown() == accelerator.IsAltDown()) {
      return Error::kTooSimple;
    }
    if (!Listen(keys)) {
      Update();
      return Error::kTaken;
    }
  }
  prefs->SetString(kStopShortcutPref, keys);
  Update();
  return Error::kNone;
}

void StopShortcut::SetCanStop(Delegate* delegate, bool can_stop) {
  if (!can_stop) {
    std::erase(delegates_, delegate);
  } else if (!std::ranges::contains(delegates_, delegate)) {
    delegates_.push_back(delegate);
  }
  Update();
}

void StopShortcut::Update() {
  const std::string keys =
      delegates_.empty()
          ? std::string()
          : g_browser_process->local_state()->GetString(kStopShortcutPref);
  if (Listen(keys)) {
    taken_keys_.clear();
  } else if (taken_keys_ != keys) {
    taken_keys_ = keys;
    delegates_.front()->TellTaken();
  }
}

bool StopShortcut::Listen(const std::string& keys) {
  if (keys == keys_) {
    return true;
  }
  ui::GlobalAcceleratorListener* const listener =
      ui::GlobalAcceleratorListener::GetInstance();
  if (!keys_.empty()) {
    listener->UnregisterAccelerators(this);
    keys_.clear();
  }
  if (keys.empty()) {
    return true;
  }
  if (!listener || !listener->RegisterAccelerator(
                       ui::Command::StringToAccelerator(keys), this)) {
    return false;
  }
  keys_ = keys;
  return true;
}

void StopShortcut::OnKeyPressed(const ui::Accelerator& accelerator) {
  if (delegates_.empty()) {
    return;
  }
  // They can say that there's nothing else to stop while they do it.
  const std::vector<raw_ptr<Delegate>> delegates = delegates_;
  for (Delegate* const delegate : delegates) {
    delegate->StopAll();
  }
  delegates.front()->TellStopped();
}

void StopShortcut::ExecuteCommand(const std::string& accelerator_group_id,
                                  const std::string& command_id) {}

}  // namespace munkin
