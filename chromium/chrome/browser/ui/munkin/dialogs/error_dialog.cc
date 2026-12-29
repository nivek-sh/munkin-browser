// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/dialogs/error_dialog.h"

#include "base/functional/callback_helpers.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/constrained_window/constrained_window_views.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"

namespace munkin {

void ShowErrorDialog(BrowserWindowInterface* browser, int message) {
  constrained_window::ShowBrowserModal(
      ui::DialogModel::Builder()
          .SetInternalName("MunkinError")
          .SetTitle(l10n_util::GetStringUTF16(message))
          .SetIsAlertDialog()
          .AddOkButton(base::DoNothing())
          .Build(),
      browser->GetWindow()->GetNativeWindow());
}

}  // namespace munkin
