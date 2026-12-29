// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_GLANCE_WINDOW_GLANCES_H_
#define CHROME_BROWSER_UI_MUNKIN_GLANCE_WINDOW_GLANCES_H_

#include <map>
#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "chrome/browser/ui/munkin/glance/glances.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "url/gurl.h"

class PrefService;

namespace munkin {

// The glances of a window. It only knows which tab is over which. GlanceFrame
// is what shows them.
class WindowGlances : public Glances, public TabStripModelObserver {
 public:
  // What to do with a glance that stops being one.
  enum class Place { kInOwnTab, kBesideBase };

  explicit WindowGlances(BrowserWindowInterface* browser);
  WindowGlances(const WindowGlances&) = delete;
  WindowGlances& operator=(const WindowGlances&) = delete;
  ~WindowGlances() override;

  // Returns the glance that the window shows, or null if it doesn't.
  tabs::TabInterface* GetShownGlance() const;

  // These do nothing if the window doesn't show a glance.
  void Close();
  void Release(Place place);

  // Returns the link that the mouse is over in `contents`, if there is one.
  GURL GetHoveredLink(content::WebContents* contents) const override;
  // Returns the contents that the mouse was last over a link of.
  content::WebContents* GetHoveredContents() const;

  base::WeakPtr<WindowGlances> GetWeakPtr();

  // Opens the link to `url` that has been clicked in `contents`. If they're the
  // ones of a glance, it stays in it.
  void OpenLink(content::WebContents* contents, const GURL& url);

  // Runs `callback` when a glance stops being one without the active tab
  // changing.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

  // Glances:
  bool IsEnabled() const override;

 private:
  // Glances:
  tabs::TabHandle FindBase(tabs::TabHandle tab) const override;
  tabs::TabHandle FindGlance(tabs::TabHandle tab) const override;
  bool IsKeepingBase() const override;
  void OpenFrom(tabs::TabInterface* tab,
                content::OpenURLParams params) override;
  tabs::TabHandle ClaimNewTab(NavigateParams* params) override;
  void AddGlance(tabs::TabHandle tab, tabs::TabHandle base) override;
  void CloseGlanceOf(tabs::TabInterface* base) override;
  void OnLinkHovered(content::WebContents* contents, const GURL& url) override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override;
  void TabGroupedStateChanged(TabStripModel* tab_strip_model,
                              std::optional<tab_groups::TabGroupId> old_group,
                              std::optional<tab_groups::TabGroupId> new_group,
                              tabs::TabInterface* tab,
                              int index) override;
  void OnSplitTabChanged(const SplitTabChange& change) override;

  // Returns the pinned tab whose link `params` opens, if it's to another site.
  tabs::TabHandle GetPinToCover(const NavigateParams& params) const;

  // Makes `tab` a tab like any other, where it is.
  void Forget(tabs::TabHandle tab);

  // Shows the glance over the active tab, once the mouse is released.
  void ReturnToGlance();
  void ReturnToGlanceSoon(base::TimeDelta delay = base::TimeDelta());

  // Hides the glances in the tab strip, which may not have followed the model
  // yet.
  void UpdateTabStrip();

  void SaveInSession(tabs::TabInterface* tab, const std::string& value);

  const PrefService& prefs() const;
  TabStripModel* model() const;

  const raw_ref<BrowserWindowInterface> browser_;

  // The base of each glance.
  std::map<tabs::TabHandle, tabs::TabHandle> bases_;

  // The base of the glance that's being opened.
  std::optional<tabs::TabHandle> opening_from_;

  // Whether a base is being activated to do something to its glance.
  bool is_keeping_base_ = false;

  base::WeakPtr<content::WebContents> hovered_contents_;
  GURL hovered_link_;

  base::RepeatingClosureList changed_callbacks_;
  ui::ScopedUnownedUserData<Glances> scoped_unowned_user_data_;
  base::WeakPtrFactory<WindowGlances> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_GLANCE_WINDOW_GLANCES_H_
