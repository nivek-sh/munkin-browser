// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_SPACES_SERVICE_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_SPACES_SERVICE_H_

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_collection_observer.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "components/keyed_service/core/keyed_service.h"

class BrowserWindowInterface;
class GURL;
class Profile;

namespace munkin {

class WindowSpaces;

struct Space {
  // Never changes, unlike the name. Tabs refer to it.
  std::string id;
  // Empty until someone gives it one.
  std::u16string name;
  // One of the ids in space_icons.h.
  std::string icon;
  // The id of the container that its new tabs open in, or an empty string for
  // none. Without a value, it's the one for all new tabs, from the settings.
  std::optional<std::string> container;
  // Without a value, it's the general one.
  std::optional<Theme> theme;
  // The sites that always open in it, as in site_rules.h. No two spaces have
  // the same one.
  std::vector<std::string> sites;
};

// The spaces of a profile, which all of its normal windows share, although each
// window shows its own tabs of them. There's always at least one.
class SpacesService : public KeyedService, public BrowserCollectionObserver {
 public:
  explicit SpacesService(Profile* profile);
  SpacesService(const SpacesService&) = delete;
  SpacesService& operator=(const SpacesService&) = delete;
  ~SpacesService() override;

  const std::vector<Space>& spaces() const { return spaces_; }

  // Returns the position of the space in spaces(), if it still exists.
  std::optional<size_t> GetIndex(std::string_view id) const;

  // Returns the name to show for the space at `index`.
  std::u16string GetDisplayName(size_t index) const;

  // Adds a space at the end, and returns the id that it gives it.
  std::string Add(Space space);
  // Adds the spaces that don't exist, with the ids that they have, to put back
  // the ones that saved tabs were in.
  void AddMissing(const std::vector<Space>& spaces);
  // Replaces the space with the same id.
  void Edit(const Space& space);
  void Move(std::string_view id, int offset);

  // Its tabs go to the space next to it. Does nothing with the last space.
  void Remove(std::string_view id);
  // Runs `callback` with the id of a space that has been removed, and with the
  // one that its tabs go to.
  using RemovedCallbackList =
      base::RepeatingCallbackList<void(const std::string& space,
                                       const std::string& heir)>;
  base::CallbackListSubscription RegisterRemoved(
      RemovedCallbackList::CallbackType callback);

  // Returns the space whose sites have the closest match for the page at `url`,
  // or null if none of them do.
  const Space* FindSpaceForPage(const GURL& url) const;
  // Returns the site that decides it, or an empty string.
  std::string FindSiteForPage(const GURL& url) const;
  // Makes `site` always open in the space with this id, or in none if it's
  // empty.
  void SetSpaceForSite(const std::string& site, std::string_view id);

  // Which space the pins of Helium's list are in, by their ids. It's an empty
  // string for the ones that were put in every space, and there's no value for
  // the ones that nobody has decided about, which are in every space too.
  std::optional<std::string> GetPinSpace(const std::string& pin) const;
  void SetPinSpaces(const std::map<std::string, std::string>& spaces);

  // Returns null for windows without spaces, like popups and apps.
  WindowSpaces* GetOrCreate(BrowserWindowInterface* browser);

  // Runs `callback` once there's a new normal window that's ready to be used.
  void RunWithNextWindow(
      base::OnceCallback<void(BrowserWindowInterface*)> callback);

  // Returns the space that a new window starts with.
  std::string GetInitialSpace();

  // KeyedService:
  void Shutdown() override;

 private:
  // BrowserCollectionObserver:
  void OnBrowserCreated(BrowserWindowInterface* browser) override;
  void OnBrowserClosed(BrowserWindowInterface* browser) override;

  // The closest match for a page.
  struct PageMatch {
    raw_ptr<const Space> space = nullptr;
    std::string site;
  };
  PageMatch MatchPage(const GURL& url) const;

  // Takes the sites of `space` from the other ones.
  void TakeSites(const Space& space);

  void RunNextWindowCallbacks();

  void Load();
  // Saves the spaces, and tells the windows.
  void OnChanged();
  void SavePinSpaces();

  const raw_ref<Profile> profile_;
  std::vector<Space> spaces_;
  std::map<std::string, std::string> pin_spaces_;
  std::map<BrowserWindowInterface*, std::unique_ptr<WindowSpaces>> windows_;
  std::vector<base::OnceCallback<void(BrowserWindowInterface*)>>
      next_window_callbacks_;
  RemovedCallbackList removed_callbacks_;
  base::ScopedObservation<ProfileBrowserCollection, BrowserCollectionObserver>
      observation_{this};
  base::WeakPtrFactory<SpacesService> weak_factory_{this};
};

class SpacesServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns null for incognito and guest profiles, and when spaces are off.
  static SpacesService* GetForProfile(Profile* profile);
  static SpacesServiceFactory* GetInstance();

 private:
  friend class base::NoDestructor<SpacesServiceFactory>;
  SpacesServiceFactory();
  ~SpacesServiceFactory() override;

  // ProfileKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
  bool ServiceIsCreatedWithBrowserContext() const override;
  bool ServiceIsNULLWhileTesting() const override;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_SPACES_SERVICE_H_
