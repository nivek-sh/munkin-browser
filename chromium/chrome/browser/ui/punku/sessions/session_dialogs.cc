// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/punku/sessions/session_dialogs.h"

#include <memory>
#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/i18n/file_util_icu.h"
#include "base/i18n/icubridge/date_time_formatter.h"
#include "base/i18n/icubridge/icu_bridge.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/punku/sessions/session_store.h"
#include "chrome/browser/ui/select_file_policy/chrome_select_file_policy.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "chrome/browser/ui/views/toolbar/app_menu_control.h"
#include "chrome/grit/generated_resources.h"
#include "components/constrained_window/constrained_window_views.h"
#include "ui/base/base_window.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/shell_dialogs/select_file_dialog.h"
#include "ui/shell_dialogs/selected_file_info.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/bubble/bubble_dialog_model_host.h"
#include "ui/views/widget/widget.h"

namespace punku {

namespace {

using ButtonParams = ui::DialogModel::Button::Params;

DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kNameField);
DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kOnlyWindowField);

constexpr base::FilePath::CharType kExtension[] = FILE_PATH_LITERAL("json");

std::u16string FormatTime(base::Time time) {
  return base::i18n::IcuBridge::GetInstance().date_time_formatter().Format(
      time, base::i18n::datetime_options::YMDT::Medium().with_time_precision(
                base::i18n::DateTimeFormatterOptions::TimePrecision::kMinute));
}

std::u16string GetContents(const SessionInfo& session) {
  const std::u16string tabs =
      l10n_util::GetPluralStringFUTF16(IDS_PUNKU_SESSIONS_TABS, session.tabs);
  return session.windows == 1
             ? tabs
             : l10n_util::GetStringFUTF16(
                   IDS_PUNKU_SESSIONS_WINDOWS_AND_TABS,
                   l10n_util::GetPluralStringFUTF16(IDS_PUNKU_SESSIONS_WINDOWS,
                                                    session.windows),
                   tabs);
}

void ShowInWindow(BrowserWindowInterface* browser,
                  std::unique_ptr<ui::DialogModel> dialog) {
  constrained_window::ShowBrowserModal(std::move(dialog),
                                       browser->GetWindow()->GetNativeWindow());
}

// Asks for the name of a session.
class NameDialog : public ui::DialogModelDelegate {
 public:
  using AcceptedCallback =
      base::OnceCallback<void(const std::u16string& name, bool only_window)>;

  static void Show(BrowserWindowInterface* browser,
                   int title,
                   int button,
                   const std::u16string& name,
                   bool offer_only_window,
                   AcceptedCallback accepted) {
    auto delegate = std::make_unique<NameDialog>(name, std::move(accepted));
    auto on_accepted = base::BindOnce(&NameDialog::OnAccepted,
                                      base::Unretained(delegate.get()));
    ui::DialogModel::Builder builder(std::move(delegate));
    builder.SetInternalName("PunkuSessionName")
        .SetTitle(l10n_util::GetStringUTF16(title))
        .AddTextfield(kNameField,
                      l10n_util::GetStringUTF16(IDS_PUNKU_SESSIONS_NAME_LABEL),
                      name)
        .AddOkButton(std::move(on_accepted),
                     ButtonParams().SetLabel(l10n_util::GetStringUTF16(button)))
        .AddCancelButton(base::DoNothing())
        .SetInitiallyFocusedField(kNameField);
    if (offer_only_window) {
      builder.AddCheckbox(
          kOnlyWindowField,
          ui::DialogModelLabel(IDS_PUNKU_SESSIONS_ONLY_THIS_WINDOW));
    }
    ShowInWindow(browser, builder.Build());
  }

  NameDialog(const std::u16string& suggested_name, AcceptedCallback accepted)
      : suggested_name_(suggested_name), accepted_(std::move(accepted)) {}

  void OnAccepted() {
    const std::u16string name(base::TrimWhitespace(
        dialog_model()->GetTextfieldByUniqueId(kNameField)->text(),
        base::TRIM_ALL));
    std::move(accepted_).Run(name.empty() ? suggested_name_ : name,
                             dialog_model()->HasField(kOnlyWindowField) &&
                                 dialog_model()
                                     ->GetCheckboxByUniqueId(kOnlyWindowField)
                                     ->is_checked());
  }

 private:
  const std::u16string suggested_name_;
  AcceptedCallback accepted_;
};

void ShowConfirmation(BrowserWindowInterface* browser,
                      const std::u16string& title,
                      int body,
                      int button,
                      base::OnceClosure accepted) {
  ShowInWindow(browser, ui::DialogModel::Builder()
                            .SetInternalName("PunkuSessionConfirmation")
                            .SetTitle(title)
                            .AddParagraph(ui::DialogModelLabel(body))
                            .AddOkButton(std::move(accepted),
                                         ButtonParams().SetLabel(
                                             l10n_util::GetStringUTF16(button)))
                            .AddCancelButton(base::DoNothing())
                            .Build());
}

// Shows the system's dialog to choose a file, and deletes itself after.
class FileChooser : public ui::SelectFileDialog::Listener {
 public:
  using ChosenCallback = base::OnceCallback<void(const base::FilePath&)>;

  static void Show(BrowserWindowInterface* browser,
                   ui::SelectFileDialog::Type type,
                   int title,
                   const base::FilePath& name,
                   ChosenCallback chosen) {
    (new FileChooser(browser, std::move(chosen)))
        ->Show(type, title, name, browser->GetWindow()->GetNativeWindow());
  }

  FileChooser(const FileChooser&) = delete;
  FileChooser& operator=(const FileChooser&) = delete;

 private:
  FileChooser(BrowserWindowInterface* browser, ChosenCallback chosen)
      : profile_(browser->GetProfile()->GetWeakPtr()),
        chosen_(std::move(chosen)),
        dialog_(ui::SelectFileDialog::Create(
            this,
            std::make_unique<ChromeSelectFilePolicy>(nullptr))) {}
  ~FileChooser() override { dialog_->ListenerDestroyed(); }

  void Show(ui::SelectFileDialog::Type type,
            int title,
            const base::FilePath& name,
            gfx::NativeWindow window) {
    ui::SelectFileDialog::FileTypeInfo file_types({kExtension});
    file_types.include_all_files = true;
    dialog_->SelectFile(type, l10n_util::GetStringUTF16(title),
                        profile_->last_selected_directory().Append(name),
                        &file_types, /*file_type_index=*/1, kExtension, window);
  }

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

std::u16string GetSessionDetails(const SessionInfo& session) {
  return l10n_util::GetStringFUTF16(IDS_PUNKU_SESSIONS_DETAILS,
                                    FormatTime(session.time),
                                    GetContents(session));
}

void ShowSaveSessionDialog(
    BrowserWindowInterface* browser,
    base::OnceCallback<void(const std::u16string&, bool)> accepted) {
  int windows = 0;
  ProfileBrowserCollection::GetForProfile(browser->GetProfile())
      ->ForEach([&](BrowserWindowInterface* other) {
        if (other->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
          ++windows;
        }
        return true;
      });
  NameDialog::Show(browser, IDS_PUNKU_SESSIONS_SAVE_TITLE,
                   IDS_PUNKU_SESSIONS_SAVE_BUTTON,
                   FormatTime(base::Time::Now()),
                   /*offer_only_window=*/windows > 1, std::move(accepted));
}

void ShowRenameSessionDialog(
    BrowserWindowInterface* browser,
    const std::u16string& name,
    base::OnceCallback<void(const std::u16string&)> accepted) {
  NameDialog::Show(
      browser, IDS_PUNKU_SESSIONS_RENAME_TITLE,
      IDS_PUNKU_SESSIONS_RENAME_BUTTON, name, /*offer_only_window=*/false,
      base::BindOnce(
          [](base::OnceCallback<void(const std::u16string&)> accepted,
             const std::u16string& name,
             bool only_window) { std::move(accepted).Run(name); },
          std::move(accepted)));
}

void ShowReplaceSessionDialog(BrowserWindowInterface* browser,
                              const std::u16string& name,
                              base::OnceClosure accepted) {
  ShowConfirmation(
      browser,
      l10n_util::GetStringFUTF16(IDS_PUNKU_SESSIONS_REPLACE_TITLE, name),
      IDS_PUNKU_SESSIONS_REPLACE_BODY, IDS_PUNKU_SESSIONS_REPLACE_BUTTON,
      std::move(accepted));
}

void ShowDeleteSessionDialog(BrowserWindowInterface* browser,
                             const std::u16string& name,
                             base::OnceClosure accepted) {
  ShowConfirmation(
      browser,
      l10n_util::GetStringFUTF16(IDS_PUNKU_SESSIONS_DELETE_TITLE, name),
      IDS_PUNKU_SESSIONS_DELETE_BODY, IDS_PUNKU_SESSIONS_DELETE_BUTTON,
      std::move(accepted));
}

void ShowDeleteCopiesDialog(BrowserWindowInterface* browser,
                            base::OnceClosure accepted) {
  ShowConfirmation(
      browser,
      l10n_util::GetStringUTF16(IDS_PUNKU_SESSIONS_DELETE_COPIES_TITLE),
      IDS_PUNKU_SESSIONS_DELETE_BODY, IDS_PUNKU_SESSIONS_DELETE_BUTTON,
      std::move(accepted));
}

void ShowSessionImportedDialog(BrowserWindowInterface* browser,
                               const SessionInfo& session,
                               base::OnceClosure open) {
  ShowInWindow(
      browser,
      ui::DialogModel::Builder()
          .SetInternalName("PunkuSessionImported")
          .SetTitle(l10n_util::GetStringFUTF16(
              IDS_PUNKU_SESSIONS_IMPORTED_TITLE, session.name))
          .AddParagraph(ui::DialogModelLabel(l10n_util::GetStringFUTF16(
              IDS_PUNKU_SESSIONS_IMPORTED_BODY, GetContents(session))))
          .AddOkButton(std::move(open),
                       ButtonParams().SetLabel(
                           l10n_util::GetStringUTF16(IDS_PUNKU_SESSIONS_OPEN)))
          .AddCancelButton(base::DoNothing(),
                           ButtonParams().SetLabel(l10n_util::GetStringUTF16(
                               IDS_PUNKU_SESSIONS_NOT_NOW)))
          .Build());
}

void ShowSessionRecoveryBubble(BrowserWindowInterface* browser,
                               const SessionInfo& copy,
                               base::OnceClosure open) {
  BrowserView* const browser_view =
      BrowserView::GetBrowserViewForBrowser(browser);
  if (!browser_view) {
    return;
  }
  auto* const menu_button =
      browser_view->toolbar_button_provider()->GetAppMenuControl();
  auto bubble = std::make_unique<views::BubbleDialogModelHost>(
      ui::DialogModel::Builder()
          .SetInternalName("PunkuSessionRecovery")
          .SetTitle(l10n_util::GetStringUTF16(IDS_PUNKU_SESSIONS_RECOVER_TITLE))
          .DisableCloseOnDeactivate()
          .SetIsAlertDialog()
          .AddParagraph(ui::DialogModelLabel(l10n_util::GetStringFUTF16(
              IDS_PUNKU_SESSIONS_RECOVER_BODY, FormatTime(copy.time),
              GetContents(copy))))
          .AddOkButton(std::move(open),
                       ButtonParams().SetLabel(l10n_util::GetStringUTF16(
                           IDS_PUNKU_SESSIONS_RECOVER_BUTTON)))
          .AddCancelButton(base::DoNothing(),
                           ButtonParams().SetLabel(l10n_util::GetStringUTF16(
                               IDS_PUNKU_SESSIONS_NOT_NOW)))
          .Build(),
      menu_button ? menu_button->GetAnchor() : views::BubbleAnchor(),
      views::BubbleBorder::TOP_RIGHT);
  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(bubble), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->Show();
}

void ChooseFileToExport(
    BrowserWindowInterface* browser,
    const std::u16string& name,
    base::OnceCallback<void(const base::FilePath&)> chosen) {
  std::u16string file = name;
  base::i18n::ReplaceIllegalCharacters(&file, '-');
  FileChooser::Show(
      browser, ui::SelectFileDialog::SELECT_SAVEAS_FILE,
      IDS_PUNKU_SESSIONS_EXPORT_TITLE,
      base::FilePath::FromUTF16Unsafe(file).AddExtension(kExtension),
      std::move(chosen));
}

void ChooseFileToImport(
    BrowserWindowInterface* browser,
    base::OnceCallback<void(const base::FilePath&)> chosen) {
  FileChooser::Show(browser, ui::SelectFileDialog::SELECT_OPEN_FILE,
                    IDS_PUNKU_SESSIONS_IMPORT_TITLE, base::FilePath(),
                    std::move(chosen));
}

void ShowSessionErrorUnless(base::WeakPtr<BrowserWindowInterface> browser,
                            SessionError error,
                            bool success) {
  if (success || !browser) {
    return;
  }
  int message = 0;
  switch (error) {
    case SessionError::kSave:
      message = IDS_PUNKU_SESSIONS_SAVE_ERROR;
      break;
    case SessionError::kChange:
      message = IDS_PUNKU_SESSIONS_CHANGE_ERROR;
      break;
    case SessionError::kOpen:
      message = IDS_PUNKU_SESSIONS_OPEN_ERROR;
      break;
    case SessionError::kExport:
      message = IDS_PUNKU_SESSIONS_EXPORT_ERROR;
      break;
    case SessionError::kImport:
      message = IDS_PUNKU_SESSIONS_IMPORT_ERROR;
      break;
  }
  ShowInWindow(browser.get(), ui::DialogModel::Builder()
                                  .SetInternalName("PunkuSessionError")
                                  .SetTitle(l10n_util::GetStringUTF16(message))
                                  .SetIsAlertDialog()
                                  .AddOkButton(base::DoNothing())
                                  .Build());
}

}  // namespace punku
