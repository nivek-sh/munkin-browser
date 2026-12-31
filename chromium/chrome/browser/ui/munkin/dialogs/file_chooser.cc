// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/dialogs/file_chooser.h"

#include <memory>
#include <utility>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/i18n/file_util_icu.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/select_file_policy/chrome_select_file_policy.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/native_ui_types.h"
#include "ui/shell_dialogs/selected_file_info.h"

namespace munkin {

namespace {

constexpr base::FilePath::CharType kExtension[] = FILE_PATH_LITERAL("json");

// Deletes itself when the dialog closes.
class FileChooser : public ui::SelectFileDialog::Listener {
 public:
  using ChosenCallback = base::OnceCallback<void(const base::FilePath&)>;

  FileChooser(BrowserWindowInterface* browser, ChosenCallback chosen)
      : profile_(browser->GetProfile()->GetWeakPtr()),
        chosen_(std::move(chosen)),
        dialog_(ui::SelectFileDialog::Create(
            this,
            std::make_unique<ChromeSelectFilePolicy>(nullptr))) {}
  FileChooser(const FileChooser&) = delete;
  FileChooser& operator=(const FileChooser&) = delete;

  // `extension` is the one of the files that it shows, or empty for all.
  void Show(ui::SelectFileDialog::Type type,
            int title,
            const base::FilePath& name,
            const base::FilePath::StringType& extension,
            gfx::NativeWindow window) {
    ui::SelectFileDialog::FileTypeInfo file_types;
    if (!extension.empty()) {
      file_types = ui::SelectFileDialog::FileTypeInfo({extension});
    }
    file_types.include_all_files = true;
    dialog_->SelectFile(
        type, l10n_util::GetStringUTF16(title),
        profile_->last_selected_directory().Append(name), &file_types,
        /*file_type_index=*/extension.empty() ? 0 : 1, extension, window);
  }

 private:
  ~FileChooser() override { dialog_->ListenerDestroyed(); }

  // ui::SelectFileDialog::Listener:
  void FileSelected(const ui::SelectedFileInfo& file, int index) override {
    if (profile_) {
      profile_->set_last_selected_directory(file.path().DirName());
    }
    std::move(chosen_).Run(file.path());
    delete this;
  }
  void FileSelectionCanceled() override { delete this; }

  const base::WeakPtr<Profile> profile_;
  ChosenCallback chosen_;
  const scoped_refptr<ui::SelectFileDialog> dialog_;
};

}  // namespace

void ChooseJsonFile(BrowserWindowInterface* browser,
                    ui::SelectFileDialog::Type type,
                    int title,
                    const std::u16string& name,
                    base::OnceCallback<void(const base::FilePath&)> chosen) {
  base::FilePath file;
  if (!name.empty()) {
    std::u16string valid_name = name;
    base::i18n::ReplaceIllegalCharacters(&valid_name, '-');
    file = base::FilePath::FromUTF16Unsafe(valid_name).AddExtension(kExtension);
  }
  (new FileChooser(browser, std::move(chosen)))
      ->Show(type, title, file, kExtension,
             browser->GetWindow()->GetNativeWindow());
}

void ChooseFile(BrowserWindowInterface* browser,
                int title,
                base::OnceCallback<void(const base::FilePath&)> chosen) {
  (new FileChooser(browser, std::move(chosen)))
      ->Show(ui::SelectFileDialog::SELECT_OPEN_FILE, title, base::FilePath(),
             /*extension=*/{}, browser->GetWindow()->GetNativeWindow());
}

}  // namespace munkin
