// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/search_client.h"

#include <string>
#include <utility>

#include "base/containers/span.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_provider_client.h"
#include "chrome/browser/extensions/api/omnibox/omnibox_api.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/location_bar/location_bar.h"
#include "chrome/browser/ui/munkin/search/picture.h"
#include "chrome/browser/ui/munkin/search/picture_engines.h"
#include "chrome/browser/ui/munkin/search/picture_question.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/omnibox/chrome_omnibox_navigation_observer.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_provider.h"
#include "components/omnibox/browser/location_bar_model.h"
#include "components/omnibox/common/omnibox_features.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/sessions/content/session_tab_helper.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "net/http/http_request_headers.h"
#include "services/network/public/cpp/resource_request_body.h"
#include "skia/ext/image_operations.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/page_transition_types.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/gfx/paint_vector_icon.h"

namespace munkin {

namespace {

using ui::mojom::WindowOpenDisposition;

int GetIconSize() {
  return GetLayoutConstant(LayoutConstant::kLocationBarIconSize);
}

LocationBar* GetAddressBar(BrowserWindowInterface& browser) {
  return BrowserWindow::FromBrowser(&browser)->GetLocationBar();
}

// Returns `match` without the providers, that go away with the search.
AutocompleteMatch WithoutProviders(AutocompleteMatch match) {
  match.provider = nullptr;
  for (AutocompleteMatch& duplicate : match.duplicate_matches) {
    duplicate = WithoutProviders(std::move(duplicate));
  }
  return match;
}

}  // namespace

SearchClient::SearchClient(BrowserWindowInterface* browser,
                           SearchTarget target,
                           base::RepeatingClosure on_changed,
                           base::RepeatingClosure on_opened)
    // Without a page, because it may be closed while this is open.
    : SearchboxOmniboxClient(browser->GetProfile(), /*web_contents=*/nullptr),
      browser_(*browser),
      target_(target),
      on_changed_(std::move(on_changed)),
      on_opened_(std::move(on_opened)),
      favicon_cache_(FaviconServiceFactory::GetForProfile(
                         browser->GetProfile(),
                         ServiceAccessType::EXPLICIT_ACCESS),
                     HistoryServiceFactory::GetForProfile(
                         browser->GetProfile(),
                         ServiceAccessType::EXPLICIT_ACCESS)) {}

SearchClient::~SearchClient() = default;

std::unique_ptr<AutocompleteProviderClient>
SearchClient::CreateAutocompleteProviderClient() {
  // The engine that owns it goes away before this.
  return std::make_unique<ChromeAutocompleteProviderClient>(
      profile_,
      base::BindRepeating(&SearchClient::GetPage, base::Unretained(this)));
}

bool SearchClient::CurrentPageExists() const {
  return target_ == SearchTarget::kCurrentTab && GetPage();
}

const GURL& SearchClient::GetURL() const {
  return CurrentPageExists() ? GetPage()->GetVisibleURL()
                             : SearchboxOmniboxClient::GetURL();
}

const std::u16string& SearchClient::GetTitle() const {
  return CurrentPageExists() ? GetPage()->GetTitle()
                             : SearchboxOmniboxClient::GetTitle();
}

bool SearchClient::IsPasteAndGoEnabled() const {
  return true;
}

SessionID SearchClient::GetSessionID() const {
  content::WebContents* const page = GetPage();
  return page ? sessions::SessionTabHelper::IdForTab(page)
              : SessionID::InvalidValue();
}

bool SearchClient::ShouldDefaultTypedNavigationsToHttps() const {
  return base::FeatureList::IsEnabled(omnibox::kDefaultTypedNavigationsToHttps);
}

gfx::Image SearchClient::GetExtensionIcon(
    const TemplateURL* template_url) const {
  return extensions::OmniboxAPI::Get(profile_)->GetOmniboxIcon(
      template_url->GetExtensionId());
}

gfx::Image SearchClient::GetSizedIcon(const SkBitmap* bitmap) const {
  return gfx::Image(gfx::ImageSkiaOperations::CreateResizedImage(
      gfx::ImageSkia::CreateFrom1xBitmap(*bitmap),
      skia::ImageOperations::RESIZE_LANCZOS3,
      gfx::Size(GetIconSize(), GetIconSize())));
}

gfx::Image SearchClient::GetSizedIcon(const gfx::VectorIcon& icon,
                                      SkColor color) const {
  return gfx::Image(gfx::CreateVectorIcon(icon, GetIconSize(), color));
}

gfx::Image SearchClient::GetSizedIcon(const gfx::Image& icon) const {
  return icon;
}

gfx::Image SearchClient::GetFaviconForPageUrl(
    const GURL& page_url,
    FaviconFetchedCallback on_favicon_fetched) {
  return favicon_cache_.GetFaviconForPageUrl(page_url,
                                             std::move(on_favicon_fetched));
}

gfx::Image SearchClient::GetFaviconForIconUrl(
    const GURL& icon_url,
    FaviconFetchedCallback on_favicon_fetched,
    bool notify_on_empty) {
  return favicon_cache_.GetFaviconForIconUrl(
      icon_url, std::move(on_favicon_fetched), notify_on_empty);
}

std::u16string SearchClient::GetFormattedFullURL() const {
  return CurrentPageExists() ? GetAddressBar(*browser_)
                                   ->GetLocationBarModel()
                                   ->GetFormattedFullURL()
                             : std::u16string();
}

std::u16string SearchClient::GetURLForDisplay() const {
  return GetFormattedFullURL();
}

GURL SearchClient::GetNavigationEntryURL() const {
  return CurrentPageExists()
             ? GetAddressBar(*browser_)->GetLocationBarModel()->GetURL()
             : GURL();
}

metrics::OmniboxEventProto::PageClassification
SearchClient::GetPageClassification(bool is_prefetch) const {
  return CurrentPageExists() ? GetAddressBar(*browser_)
                                   ->GetLocationBarModel()
                                   ->GetPageClassification(is_prefetch)
                             : metrics::OmniboxEventProto::
                                   INSTANT_NTP_WITH_OMNIBOX_AS_STARTING_FOCUS;
}

void SearchClient::ProcessExtensionMatch(const std::u16string& text,
                                         const TemplateURL* template_url,
                                         const AutocompleteMatch& match,
                                         WindowOpenDisposition disposition) {
  content::WebContents* const page = GetPage();
  if (!page) {
    return;
  }
  std::u16string input = match.fill_into_edit;
  if (match.provider->type() !=
      AutocompleteProvider::Type::kUnscopedExtension) {
    AutocompleteInput::SplitKeywordFromInput(
        match.fill_into_edit, /*trim_leading_whitespace=*/true, &input);
  }
  extensions::ExtensionOmniboxEventRouter::OnInputEntered(
      page, template_url->GetExtensionId(), base::UTF16ToUTF8(input),
      Adapt(disposition));
  on_opened_.Run();
}

void SearchClient::OnTextChanged(const AutocompleteMatch& current_match,
                                 bool user_input_in_progress,
                                 const std::u16string& user_text,
                                 const AutocompleteResult& result,
                                 bool has_focus) {
  on_changed_.Run();
}

void SearchClient::OnAutocompleteAccept(
    const GURL& destination_url,
    TemplateURLRef::PostContent* post_content,
    WindowOpenDisposition disposition,
    ui::PageTransition transition,
    omnibox::AutocompleteMatchType match_type,
    base::TimeTicks match_selection_timestamp,
    bool destination_url_entered_without_scheme,
    bool destination_url_entered_with_http_scheme,
    const std::u16string& text,
    const AutocompleteMatch& match,
    const AutocompleteMatch& alternative_nav_match) {
  std::string extra_headers;
  for (const auto& [name, value] : match.extra_headers) {
    base::StrAppend(&extra_headers, {name, ": ", value, "\r\n"});
  }

  disposition = Adapt(disposition);
  const base::WeakPtr<content::NavigationHandle> navigation =
      Open(LocationBar::NavigationParams(
          destination_url, disposition, transition, match_selection_timestamp,
          destination_url_entered_without_scheme,
          destination_url_entered_with_http_scheme, extra_headers));
  // It waits for the page, and the search will be gone by then.
  ChromeOmniboxNavigationObserver::Create(
      navigation.get(), profile_, text, WithoutProviders(match),
      WithoutProviders(alternative_nav_match));

  if (disposition != WindowOpenDisposition::kNewBackgroundTab) {
    on_opened_.Run();
  }
}

void SearchClient::OpenUrl(GURL url, WindowOpenDisposition disposition) {
  NavigateParams params(&browser_.get(), url, ui::PAGE_TRANSITION_GENERATED);
  params.disposition = Adapt(disposition);
  Navigate(&params);
  on_opened_.Run();
}

void SearchClient::SearchText(const TemplateURL& engine,
                              const std::u16string& text) {
  const GURL url(engine.url_ref().ReplaceSearchTerms(
      TemplateURLRef::SearchTermsArgs(text),
      GetTemplateURLService()->search_terms_data(), /*post_content=*/nullptr));
  Open({.destination_url = url,
        .disposition = Adapt(WindowOpenDisposition::kCurrentTab),
        .transition = ui::PAGE_TRANSITION_GENERATED,
        .match_selection_timestamp = base::TimeTicks::Now()});
  on_opened_.Run();
}

void SearchClient::SearchPicture(const PictureEngine& engine,
                                 const Picture& picture,
                                 const std::u16string& text) {
  TemplateURLRef::SearchTermsArgs args{std::u16string()};
  args.image_thumbnail_content.assign(base::as_string_view(picture.jpeg));
  args.image_thumbnail_content_type = "image/jpeg";
  args.image_original_size = picture.size;
  TemplateURLRef::PostContent content;
  const GURL url(engine.engine->image_url_ref().ReplaceSearchTerms(
      args, GetTemplateURLService()->search_terms_data(), &content));
  const std::string extra_headers = base::StrCat(
      {net::HttpRequestHeaders::kContentType, ": ", content.first, "\r\n"});
  const base::WeakPtr<content::NavigationHandle> navigation =
      Open({.destination_url = url,
            .disposition = Adapt(WindowOpenDisposition::kCurrentTab),
            .transition = ui::PAGE_TRANSITION_GENERATED,
            .match_selection_timestamp = base::TimeTicks::Now(),
            .extra_headers = extra_headers},
           network::ResourceRequestBody::CreateFromCopyOfBytes(
               base::as_byte_span(content.second)));
  if (navigation && engine.is_google && !text.empty()) {
    PictureQuestion::Ask(navigation->GetWebContents(), text);
  }
  on_opened_.Run();
}

base::WeakPtr<content::NavigationHandle> SearchClient::Open(
    const LocationBar::NavigationParams& params,
    scoped_refptr<network::ResourceRequestBody> body) {
  LocationBar* const address_bar = GetAddressBar(*browser_);
  address_bar->set_navigation_params(params);
  base::WeakPtr<content::NavigationHandle> navigation =
      chrome::OpenCurrentURLWithBody(&browser_.get(), std::move(body));
  // What they refer to is about to go away.
  address_bar->set_navigation_params({});
  return navigation;
}

content::WebContents* SearchClient::GetPage() const {
  return browser_->GetTabStripModel()->GetActiveWebContents();
}

WindowOpenDisposition SearchClient::Adapt(
    WindowOpenDisposition disposition) const {
  return target_ == SearchTarget::kNewTab &&
                 disposition == WindowOpenDisposition::kCurrentTab
             ? WindowOpenDisposition::kNewForegroundTab
             : disposition;
}

}  // namespace munkin
