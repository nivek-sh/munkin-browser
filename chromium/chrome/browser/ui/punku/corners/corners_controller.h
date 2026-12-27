// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_CORNERS_CORNERS_CONTROLLER_H_
#define CHROME_BROWSER_UI_PUNKU_CORNERS_CORNERS_CONTROLLER_H_

#include "components/prefs/pref_change_registrar.h"

class PrefService;

namespace punku {

// Gives the interface the corners that the preferences say, also when they
// change.
class CornersController {
 public:
  explicit CornersController(PrefService* local_state);
  CornersController(const CornersController&) = delete;
  CornersController& operator=(const CornersController&) = delete;
  ~CornersController();

 private:
  void Apply();
  void OnPrefChanged();

  PrefChangeRegistrar registrar_;
};

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_CORNERS_CORNERS_CONTROLLER_H_
