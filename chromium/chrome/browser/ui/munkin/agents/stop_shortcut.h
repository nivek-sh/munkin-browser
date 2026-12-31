// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_STOP_SHORTCUT_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_STOP_SHORTCUT_H_

#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/accelerators/global_accelerator_listener/global_accelerator_listener.h"

class PrefRegistrySimple;

namespace munkin {

// In the local state.
inline constexpr char kStopShortcutPref[] = "munkin.agents.stop_shortcut";

// The keys that stop the agents, whatever program is in front. They are the
// same for all the profiles of the browser, and stop the agents of all of them:
// who is in a hurry doesn't think of which one they are in.
class StopShortcut : public ui::GlobalAcceleratorListener::Observer {
 public:
  // The agents of a profile.
  class Delegate {
   public:
    virtual void StopAll() = 0;
    // Tells the person that the agents of every profile have stopped, or that
    // another program has the keys.
    virtual void TellStopped() = 0;
    virtual void TellTaken() = 0;

   protected:
    virtual ~Delegate() = default;
  };

  enum class Error {
    kNone,
    // It would take a key that people use in other programs.
    kTooSimple,
    // Another program has it.
    kTaken,
  };

  static StopShortcut& Get();
  static void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

  StopShortcut(const StopShortcut&) = delete;
  StopShortcut& operator=(const StopShortcut&) = delete;

  // Changes the keys, which are as ui::Command writes them, or empty.
  Error SetKeys(const std::string& keys);

  // It only listens while some delegate has something to stop. They have to say
  // that they don't before they are gone.
  void SetCanStop(Delegate* delegate, bool can_stop);

 private:
  friend class base::NoDestructor<StopShortcut>;
  StopShortcut();
  ~StopShortcut() override;

  // Listens to what it should.
  void Update();
  // Listens only to `keys`, or to nothing if it's empty. Returns whether it
  // could.
  bool Listen(const std::string& keys);

  // ui::GlobalAcceleratorListener::Observer:
  void OnKeyPressed(const ui::Accelerator& accelerator) override;
  void ExecuteCommand(const std::string& accelerator_group_id,
                      const std::string& command_id) override;

  // The ones with something to stop.
  std::vector<raw_ptr<Delegate>> delegates_;
  // What it listens to.
  std::string keys_;
  // The last ones that another program had, which the person knows.
  std::string taken_keys_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_STOP_SHORTCUT_H_
