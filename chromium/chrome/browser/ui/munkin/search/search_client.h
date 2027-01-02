// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_SEARCH_CLIENT_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_SEARCH_CLIENT_H_

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/location_bar/location_bar.h"
#include "chrome/browser/ui/munkin/search/centered_search.h"
#include "chrome/browser/ui/webui/cr_components/searchbox/searchbox_omnibox_client.h"
#include "components/omnibox/browser/favicon_cache.h"

class BrowserWindowInterface;

namespace content {
class NavigationHandle;
}

namespace network {
class ResourceRequestBody;
}

namespace munkin {

struct Picture;
struct PictureEngine;

// What the suggestions engine needs to know about the window, and how it opens
// what is chosen.
class SearchClient : public SearchboxOmniboxClient {
 public:
  // `on_changed` runs when the text or the search engine in use change, and
  // `on_opened` when something has been opened in front.
  SearchClient(BrowserWindowInterface* browser,
               SearchTarget target,
               base::RepeatingClosure on_changed,
               base::RepeatingClosure on_opened);
  SearchClient(const SearchClient&) = delete;
  SearchClient& operator=(const SearchClient&) = delete;
  ~SearchClient() override;

  // SearchboxOmniboxClient:
  std::unique_ptr<AutocompleteProviderClient> CreateAutocompleteProviderClient()
      override;
  bool CurrentPageExists() const override;
  const GURL& GetURL() const override;
  const std::u16string& GetTitle() const override;
  bool IsPasteAndGoEnabled() const override;
  SessionID GetSessionID() const override;
  bool ShouldDefaultTypedNavigationsToHttps() const override;
  gfx::Image GetExtensionIcon(const TemplateURL* template_url) const override;
  gfx::Image GetSizedIcon(const SkBitmap* bitmap) const override;
  gfx::Image GetSizedIcon(const gfx::VectorIcon& icon,
                          SkColor color) const override;
  gfx::Image GetSizedIcon(const gfx::Image& icon) const override;
  gfx::Image GetFaviconForPageUrl(
      const GURL& page_url,
      FaviconFetchedCallback on_favicon_fetched) override;
  gfx::Image GetFaviconForIconUrl(const GURL& icon_url,
                                  FaviconFetchedCallback on_favicon_fetched,
                                  bool notify_on_empty) override;
  std::u16string GetFormattedFullURL() const override;
  std::u16string GetURLForDisplay() const override;
  GURL GetNavigationEntryURL() const override;
  metrics::OmniboxEventProto::PageClassification GetPageClassification(
      bool is_prefetch) const override;
  void ProcessExtensionMatch(
      const std::u16string& text,
      const TemplateURL* template_url,
      const AutocompleteMatch& match,
      ui::mojom::WindowOpenDisposition disposition) override;
  void OnTextChanged(const AutocompleteMatch& current_match,
                     bool user_input_in_progress,
                     const std::u16string& user_text,
                     const AutocompleteResult& result,
                     bool has_focus) override;
  void OnAutocompleteAccept(
      const GURL& destination_url,
      TemplateURLRef::PostContent* post_content,
      ui::mojom::WindowOpenDisposition disposition,
      ui::PageTransition transition,
      omnibox::AutocompleteMatchType match_type,
      base::TimeTicks match_selection_timestamp,
      bool destination_url_entered_without_scheme,
      bool destination_url_entered_with_http_scheme,
      const std::u16string& text,
      const AutocompleteMatch& match,
      const AutocompleteMatch& alternative_nav_match) override;
  void OpenUrl(GURL url, ui::mojom::WindowOpenDisposition disposition) override;

  // Searches `text` with `engine`.
  void SearchText(const TemplateURL& engine, const std::u16string& text);
  // Sends `picture` to `engine`, and `text` too if it takes one.
  void SearchPicture(const PictureEngine& engine,
                     const Picture& picture,
                     const std::u16string& text);

 private:
  content::WebContents* GetPage() const;
  // Opens it as what is chosen in the address bar, which knows about pins,
  // incognito and the rest.
  base::WeakPtr<content::NavigationHandle> Open(
      const LocationBar::NavigationParams& params,
      scoped_refptr<network::ResourceRequestBody> body = nullptr);
  ui::mojom::WindowOpenDisposition Adapt(
      ui::mojom::WindowOpenDisposition disposition) const;

  const raw_ref<BrowserWindowInterface> browser_;
  const SearchTarget target_;
  const base::RepeatingClosure on_changed_;
  const base::RepeatingClosure on_opened_;
  FaviconCache favicon_cache_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_SEARCH_CLIENT_H_
