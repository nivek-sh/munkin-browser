// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_DIALOGS_FILE_CHOOSER_H_
#define CHROME_BROWSER_UI_MUNKIN_DIALOGS_FILE_CHOOSER_H_

#include <string>

#include "base/functional/callback_forward.h"
#include "ui/gfx/native_ui_types.h"
#include "ui/shell_dialogs/select_file_dialog.h"

class BrowserWindowInterface;
class Profile;

namespace base {
class FilePath;
}  // namespace base

namespace munkin {

// Shows the system's dialog to choose a JSON file. `title` is the id of a
// string. `name` is the one that the dialog suggests, without the extension,
// and it can have any character. `chosen` doesn't run if nobody chooses a file.
void ChooseJsonFile(BrowserWindowInterface* browser,
                    ui::SelectFileDialog::Type type,
                    int title,
                    const std::u16string& name,
                    base::OnceCallback<void(const base::FilePath&)> chosen);

// Asks for any file that is there, starting from the folder that the person
// used last.
// `window` is the one that waits for it.
void ChooseFile(Profile* profile,
                gfx::NativeWindow window,
                int title,
                base::OnceCallback<void(const base::FilePath&)> chosen);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_DIALOGS_FILE_CHOOSER_H_
