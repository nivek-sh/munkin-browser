// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/page_guard.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/weak_ptr.h"
#include "base/supports_user_data.h"
#include "base/task/bind_post_task.h"
#include "components/download/public/common/download_item.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/download_item_utils.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/web_contents.h"
#include "net/base/filename_util.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace munkin {

namespace {

constexpr char kExtensionType[] = "application/x-chrome-extension";

// Whether a frame can have it. The others open programs, for example.
bool IsForFrames(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() || url.SchemeIs(url::kAboutScheme) ||
         url.SchemeIsBlob() || url.SchemeIs(url::kDataScheme);
}

class Throttle : public content::NavigationThrottle {
 public:
  using content::NavigationThrottle::NavigationThrottle;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override { return Check(); }
  ThrottleCheckResult WillRedirectRequest() override { return Check(); }
  const char* GetNameForLogging() override { return "MunkinAgentPages"; }

 private:
  ThrottleCheckResult Check() {
    content::NavigationHandle* const navigation = navigation_handle();
    const GURL& url = navigation->GetURL();
    PageGuard* const guard =
        PageGuard::FromWebContents(navigation->GetWebContents());
    if (navigation->IsInPrerenderedMainFrame()) {
      return CANCEL_AND_IGNORE;
    }
    if (!guard || guard->is_of_person()) {
      // It has started before the person took the page.
      return PROCEED;
    }
    const bool is_main = navigation->IsInPrimaryMainFrame();
    if (!is_main && !IsForFrames(url)) {
      return CANCEL_AND_IGNORE;
    }
    // The ones that the browser starts only go back to what a form answered,
    // which nobody asks for. A form can go through several addresses.
    const bool is_form = navigation->IsPost() &&
                         navigation->IsRendererInitiated() && !has_sent_form_;
    const SiteDecision form = is_form
                                  ? guard->delegate().DecideForm(*guard, url)
                                  : SiteDecision::kAllowed;
    const SiteDecision visit = is_main
                                   ? guard->delegate().DecideVisit(*guard, url)
                                   : SiteDecision::kAllowed;
    if (std::max(visit, form) == SiteDecision::kBlocked) {
      guard->delegate().OnBlocked(*guard, url,
                                  /*is_form=*/visit != SiteDecision::kBlocked);
      return CANCEL_AND_IGNORE;
    }
    if (visit == SiteDecision::kAsk) {
      guard->delegate().AskToVisit(*guard, url, is_form, GetAnswerCallback());
      return DEFER;
    }
    if (form == SiteDecision::kAsk) {
      guard->delegate().AskToSendForm(*guard, url, GetAnswerCallback());
      return DEFER;
    }
    has_sent_form_ |= is_form;
    return PROCEED;
  }

  PageGuard::Delegate::AnswerCallback GetAnswerCallback() {
    // The answer can come at once, and then it hasn't stopped yet.
    return base::BindPostTaskToCurrentDefault(
        base::BindOnce(&Throttle::OnAnswer, weak_factory_.GetWeakPtr()));
  }

  void OnAnswer(bool is_allowed) {
    if (is_allowed) {
      // It has been told about the form too.
      has_sent_form_ = true;
      Resume();
    } else {
      CancelDeferredNavigation(CANCEL_AND_IGNORE);
    }
  }

  bool has_sent_form_ = false;
  base::WeakPtrFactory<Throttle> weak_factory_{this};
};

// Marks what agents download.
class DownloadMark : public base::SupportsUserData::Data {
 public:
  static constexpr char kKey[] = "munkin.agent_download";

  // Whether the person has allowed it.
  bool is_allowed = false;
};

}  // namespace

PageGuard::PageGuard(content::WebContents* contents,
                     Delegate* delegate,
                     const std::string& space,
                     const PageGuard* opener)
    : content::WebContentsUserData<PageGuard>(*contents),
      delegate_(*delegate),
      space_(space),
      allowed_sites_(opener ? opener->allowed_sites_
                            : std::vector<std::string>()),
      is_of_person_(opener && opener->is_of_person_) {}

PageGuard::~PageGuard() = default;

// static
bool PageGuard::IsAgentPage(content::WebContents* contents) {
  const PageGuard* const guard = contents ? FromWebContents(contents) : nullptr;
  return guard && !guard->is_of_person();
}

// static
void PageGuard::MaybeCreateAndAddThrottle(
    content::NavigationThrottleRegistry& registry) {
  if (IsAgentPage(registry.GetNavigationHandle().GetWebContents())) {
    registry.AddThrottle(std::make_unique<Throttle>(registry));
  }
}

// static
bool PageGuard::MustHoldDownload(const download::DownloadItem* item) {
  const auto* const mark =
      static_cast<const DownloadMark*>(item->GetUserData(DownloadMark::kKey));
  return mark ? !mark->is_allowed
              : IsAgentPage(content::DownloadItemUtils::GetWebContents(item));
}

// static
void PageGuard::HoldDownload(download::DownloadItem* item,
                             base::OnceClosure callback) {
  content::WebContents* const contents =
      content::DownloadItemUtils::GetWebContents(item);
  if (item->GetUserData(DownloadMark::kKey) || !contents) {
    // It's already waiting.
    return;
  }
  item->SetUserData(DownloadMark::kKey, std::make_unique<DownloadMark>());

  content::DownloadManager* const manager =
      content::DownloadItemUtils::GetBrowserContext(item)->GetDownloadManager();
  // Whatever happens to the question, the download doesn't stay there waiting.
  // Later, because it's still starting.
  base::ScopedClosureRunner remove(
      base::BindPostTaskToCurrentDefault(base::BindOnce(
          [](base::WeakPtr<content::BrowserContext> context, uint32_t id) {
            download::DownloadItem* const item =
                context ? context->GetDownloadManager()->GetDownload(id)
                        : nullptr;
            if (item) {
              item->Remove();
            }
          },
          contents->GetBrowserContext()->GetWeakPtr(), item->GetId())));
  const base::FilePath name = net::GenerateFileName(
      item->GetURL(), item->GetContentDisposition(), std::string(),
      item->GetSuggestedFilename(), item->GetMimeType(), "download");
  if (item->GetMimeType() == kExtensionType ||
      name.MatchesExtension(FILE_PATH_LITERAL(".crx"))) {
    // It would install itself.
    return;
  }
  PageGuard* const guard = FromWebContents(contents);
  guard->delegate().AskToDownload(
      *guard, item->GetURL(), name, item->GetTotalBytes(),
      base::BindOnce(
          [](content::DownloadManager* manager, uint32_t id,
             base::ScopedClosureRunner remove, base::OnceClosure callback,
             bool is_allowed) {
            download::DownloadItem* const item = manager->GetDownload(id);
            if (item && is_allowed) {
              static_cast<DownloadMark*>(item->GetUserData(DownloadMark::kKey))
                  ->is_allowed = true;
              remove.ReplaceClosure(base::DoNothing());
              std::move(callback).Run();
            }
          },
          // Questions end before the profile does.
          base::Unretained(manager), item->GetId(), std::move(remove),
          std::move(callback)));
}

// static
bool PageGuard::IsAgentDownload(const download::DownloadItem* item) {
  return item->GetUserData(DownloadMark::kKey);
}

// static
bool PageGuard::IsAgentDownload(content::DownloadManager* manager,
                                const base::FilePath& path) {
  content::DownloadManager::DownloadVector downloads;
  manager->GetAllDownloads(&downloads);
  return std::ranges::any_of(
      downloads, [&](const download::DownloadItem* item) {
        return IsAgentDownload(item) && item->GetTargetFilePath() == path;
      });
}

void PageGuard::AllowSite(const std::string& site) {
  if (!std::ranges::contains(allowed_sites_, site)) {
    allowed_sites_.push_back(site);
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(PageGuard);

}  // namespace munkin
