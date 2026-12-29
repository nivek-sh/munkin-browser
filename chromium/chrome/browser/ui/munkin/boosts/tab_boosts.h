// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_TAB_BOOSTS_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_TAB_BOOSTS_H_

#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "components/prefs/pref_change_registrar.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "url/gurl.h"

class PrefService;

namespace gfx {
class Point;
}  // namespace gfx

namespace munkin {

// Gives the pages of a tab the look that the boost of their site says.
class TabBoosts : public content::WebContentsObserver,
                  public content::WebContentsUserData<TabBoosts> {
 public:
  // A part of the page that someone has chosen.
  struct Part {
    Boost::HiddenPart part;
    // The selector for all the ones that look like it, and how many there are.
    std::string similar;
    int similar_count = 0;
  };

  ~TabBoosts() override;

  // Whether the page of `contents` can have a boost.
  static bool CanChange(content::WebContents* contents);
  // Whether the boost of the page of `contents` makes it dark.
  static bool IsPageDark(content::WebContents* contents);

  // Returns the site of the page, or an empty string if it can't have a boost.
  std::string GetSite() const;
  // Returns the id of the space of the tab, or an empty string if there are
  // no spaces or if it's in all of them.
  std::string GetSpace() const;
  PrefService& prefs() const;

  // Returns the one that the page has now, which may be the one that's being
  // previewed.
  Boost GetBoost() const;
  // Changes that one.
  void SetBoost(const Boost& boost);
  bool is_previewing() const { return preview_.has_value(); }
  // Shows `boost` in this tab without saving it, until there's no value or
  // another site.
  void SetPreview(std::optional<Boost> boost);

  // Lets people choose a part of the page. There's no value if they don't.
  using PartCallback = base::OnceCallback<void(std::optional<Part>)>;
  void PickPart(PartCallback callback);
  void StopPicking();
  // Finds the part at `point`, in the view of the page.
  void GetPartAt(const gfx::Point& point, PartCallback callback);

  // Describes the parts of the page to the AI.
  void GetOutline(base::OnceCallback<void(const std::string&)> callback);

  // Runs `callback` when the page or its boost may have changed.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

  base::WeakPtr<TabBoosts> GetWeakPtr();

 private:
  friend class content::WebContentsUserData<TabBoosts>;

  // What the renderer has to know.
  struct Style {
    std::string css;
    float text_zoom = 1;
    bool needs_background = false;

    friend bool operator==(const Style&, const Style&) = default;
  };

  explicit TabBoosts(content::WebContents* contents);

  // content::WebContentsObserver:
  void ReadyToCommitNavigation(content::NavigationHandle* handle) override;
  void DidFinishNavigation(content::NavigationHandle* handle) override;
  void OnVisibilityChanged(content::Visibility visibility) override;

  Boost GetBoostFor(const std::string& site) const;
  static Style GetStyle(const Boost& boost);
  void Send(content::RenderFrameHost* frame,
            const Style& style,
            bool is_for_next_document);
  void Run(const std::u16string& script,
           base::OnceCallback<void(base::Value)> callback);
  // Makes the page look like the boost says, if it doesn't yet.
  void Update();

  // What the page has.
  Style style_;
  bool is_dark_ = false;

  std::optional<Boost> preview_;
  std::string preview_site_;

  PrefChangeRegistrar pref_registrar_;
  base::RepeatingClosureList changed_callbacks_;
  base::WeakPtrFactory<TabBoosts> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_TAB_BOOSTS_H_
