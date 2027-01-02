// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/picture_question.h"

#include <string>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/url_util.h"
#include "ui/base/page_transition_types.h"

namespace munkin {

namespace {

constexpr char kQuestionKey[] = "q";

// Helium's own way to know it says that nothing is.
bool IsGoogle(const GURL& url) {
  return url.SchemeIs(url::kHttpsScheme) &&
         net::registry_controlled_domains::GetDomainAndRegistry(
             url, net::registry_controlled_domains::EXCLUDE_PRIVATE_REGISTRIES)
             .starts_with("google.");
}

}  // namespace

PictureQuestion::PictureQuestion(content::WebContents* page,
                                 const std::u16string& question)
    : content::WebContentsObserver(page),
      content::WebContentsUserData<PictureQuestion>(*page),
      question_(question) {}

PictureQuestion::~PictureQuestion() = default;

// static
void PictureQuestion::Ask(content::WebContents* page,
                          const std::u16string& question) {
  page->RemoveUserData(UserDataKey());
  CreateForWebContents(page, question);
}

// static
GURL PictureQuestion::AddTo(const GURL& url, const std::u16string& question) {
  std::string old;
  return IsGoogle(url) && url.path() == "/search" &&
                 (!net::GetValueForKeyInQuery(url, kQuestionKey, &old) ||
                  old.empty())
             ? net::AppendOrReplaceQueryParameter(url, kQuestionKey,
                                                  base::UTF16ToUTF8(question))
             : GURL();
}

void PictureQuestion::DidRedirectNavigation(
    content::NavigationHandle* navigation) {
  if (navigation->IsInPrimaryMainFrame()) {
    Load(AddTo(navigation->GetURL(), question_), /*replaces_entry=*/false);
  }
}

void PictureQuestion::DidFinishNavigation(
    content::NavigationHandle* navigation) {
  if (!navigation->IsInPrimaryMainFrame() || !navigation->HasCommitted() ||
      weak_factory_.HasWeakPtrs()) {
    return;
  }
  const GURL with_question = AddTo(navigation->GetURL(), question_);
  if (with_question.is_valid()) {
    Load(with_question, /*replaces_entry=*/true);
  } else if (!IsGoogle(navigation->GetURL()) ||
             navigation->GetURL().path() == "/search") {
    // The person has gone to something else. Google may ask for something
    // before it shows the results, as whether it's a person.
    web_contents()->RemoveUserData(UserDataKey());
  }
}

void PictureQuestion::Load(const GURL& url, bool replaces_entry) {
  if (!url.is_valid() || weak_factory_.HasWeakPtrs()) {
    return;
  }
  // It can't go anywhere while it's being told about a navigation.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<PictureQuestion> self, const GURL& url,
                        bool replaces_entry) {
                       if (!self) {
                         return;
                       }
                       content::WebContents* const page = self->web_contents();
                       // Deletes this.
                       page->RemoveUserData(UserDataKey());
                       content::NavigationController::LoadURLParams params(url);
                       params.transition_type = ui::PAGE_TRANSITION_GENERATED;
                       params.should_replace_current_entry = replaces_entry;
                       page->GetController().LoadURLWithParams(params);
                     },
                     weak_factory_.GetWeakPtr(), url, replaces_entry));
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(PictureQuestion);

}  // namespace munkin
