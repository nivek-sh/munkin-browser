// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSION_DIALOGS_H_
#define CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSION_DIALOGS_H_

#include <string>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"

class BrowserWindowInterface;

namespace base {
class FilePath;
}  // namespace base

namespace munkin {

struct SessionInfo;

// Says when the session was saved and what's in it.
std::u16string GetSessionDetails(const SessionInfo& session);

// Asks for a name, which is never empty, and for whether to save all the
// windows or only `browser`, if there are others.
void ShowSaveSessionDialog(BrowserWindowInterface* browser,
                           base::OnceCallback<void(const std::u16string& name,
                                                   bool only_window)> accepted);

void ShowRenameSessionDialog(
    BrowserWindowInterface* browser,
    const std::u16string& name,
    base::OnceCallback<void(const std::u16string& name)> accepted);

// These ask before losing something.
void ShowReplaceSessionDialog(BrowserWindowInterface* browser,
                              const std::u16string& name,
                              base::OnceClosure accepted);
void ShowDeleteSessionDialog(BrowserWindowInterface* browser,
                             const std::u16string& name,
                             base::OnceClosure accepted);
void ShowDeleteCopiesDialog(BrowserWindowInterface* browser,
                            base::OnceClosure accepted);

// Says that the session is in the list, and offers to open it.
void ShowSessionImportedDialog(BrowserWindowInterface* browser,
                               const SessionInfo& session,
                               base::OnceClosure open);

// Offers to open a copy because the last session was lost.
void ShowSessionRecoveryBubble(BrowserWindowInterface* browser,
                               const SessionInfo& copy,
                               base::OnceClosure open);

// These ask for the file of a session, and only run `chosen` if there's one.
void ChooseFileToExport(BrowserWindowInterface* browser,
                        const std::u16string& name,
                        base::OnceCallback<void(const base::FilePath&)> chosen);
void ChooseFileToImport(BrowserWindowInterface* browser,
                        base::OnceCallback<void(const base::FilePath&)> chosen);

enum class SessionError { kSave, kChange, kOpen, kExport, kImport };

// Shows the error unless there was `success`, or the window has been closed.
void ShowSessionErrorUnless(base::WeakPtr<BrowserWindowInterface> browser,
                            SessionError error,
                            bool success);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSION_DIALOGS_H_
