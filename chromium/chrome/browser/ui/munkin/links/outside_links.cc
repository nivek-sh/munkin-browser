// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/links/outside_links.h"

#include <utility>

#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/links/space_question.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/common/chrome_switches.h"
#include "components/prefs/pref_service.h"
#include "url/gurl.h"

namespace munkin {

bool AskForSpace(Profile* profile,
                 const base::CommandLine& command_line,
                 BrowserWindowInterface* browser,
                 StartupTabs* tabs) {
  SpacesService* const service =
      profile->IsOffTheRecord() ? nullptr
                                : SpacesServiceFactory::GetForProfile(profile);
  // These switches say where the links go.
  if (!service || service->spaces().size() == 1 ||
      !profile->GetPrefs()->GetBoolean(kAskForSpacePref) ||
      command_line.HasSwitch(switches::kOpenInNewWindow) ||
      command_line.HasSwitch(switches::kSameTab) ||
      command_line.HasSwitch(switches::kOpenInBackground)) {
    return false;
  }

  StartupTabs links;
  std::erase_if(*tabs, [&](const StartupTab& tab) {
    const bool has_to_ask = tab.type == StartupTab::Type::kNormal &&
                            !tab.storage_partition_config &&
                            tab.url.SchemeIsHTTPOrHTTPS() &&
                            !service->FindSpaceForPage(tab.url);
    if (has_to_ask) {
      links.push_back(tab);
    }
    return has_to_ask;
  });
  if (links.empty()) {
    return false;
  }
  if (browser) {
    // After the rest of the tabs, that would take the focus from the question.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(
                       [](StartupTabs links,
                          base::WeakPtr<BrowserWindowInterface> browser) {
                         if (browser) {
                           ShowSpaceQuestion(std::move(links), browser.get());
                         }
                       },
                       std::move(links), browser->GetWeakPtr()));
  } else {
    service->RunWithNextWindow(
        base::BindOnce(&ShowSpaceQuestion, std::move(links)));
  }
  return tabs->empty();
}

}  // namespace munkin
