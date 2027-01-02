// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AI_COLUMN_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AI_COLUMN_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/scoped_observation.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "ui/views/controls/resize_area_delegate.h"
#include "ui/views/view.h"

class BrowserView;
class BrowserWindowInterface;

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace views {
class ResizeArea;
class WebView;
}  // namespace views

namespace munkin {

class Conversation;

// The conversation with the AI, at the side of the page where the tabs aren't.
// It never takes the place of a side panel. A window doesn't have one if its
// profile has no AI.
class AiColumn : public views::View,
                 public views::ResizeAreaDelegate,
                 public AiService::Observer {
  METADATA_HEADER(AiColumn, views::View)

 public:
  DECLARE_USER_DATA(AiColumn);

  AiColumn(BrowserView* browser_view,
           BrowserWindowInterface* browser,
           AiService* service);
  ~AiColumn() override;

  // Adds one to `browser_view`, unless its window can't have it.
  static void AddTo(BrowserView* browser_view, BrowserWindowInterface* browser);
  // Returns the one that `browser` has, or null.
  static AiColumn* From(BrowserWindowInterface* browser);
  static AiColumn* FindIn(const views::View* browser_view);

  bool is_open() const { return is_open_; }
  void SetOpen(bool open);
  base::CallbackListSubscription RegisterOpenChanged(
      base::RepeatingClosure callback);

  // What asking something does, such as "Ask Claude about this page".
  std::u16string GetAskLabel() const;
  // Opens it and asks `question` in the space that the window shows, about the
  // page that's showing if it can be shared.
  void Ask(const std::string& question);

  // The program that AskAboutPicture() asks: the one in use, or another one if
  // it can't see them. There may be none.
  std::optional<AgentProgram> GetPictureProgram() const;
  // The same as Ask(), but about `picture`, a JPEG, and not about the page.
  // `thumbnail` is a small copy of it.
  void AskAboutPicture(const std::string& question,
                       std::vector<uint8_t> picture,
                       std::vector<uint8_t> thumbnail);

  // Whether SetOpen() would open it.
  bool CanOpen() const;
  // Opens it to ask for something that an agent has to do in `tab`.
  void OfferTab(tabs::TabHandle tab);
  // Returns the last one of OfferTab(), which is null if the page of the column
  // already has it.
  tabs::TabHandle TakeOfferedTab();
  base::CallbackListSubscription RegisterTabOffered(
      base::RepeatingClosure callback);

  bool IsRightAligned() const;

  // The one that someone has chosen, or less if there isn't so much space. Zero
  // if there isn't enough.
  int GetWidthThatFits(int available_width) const;

  // views::View:
  void Layout(PassKey) override;
  bool OnKeyPressed(const ui::KeyEvent& event) override;

 private:
  // views::ResizeAreaDelegate:
  void OnResize(int resize_amount, bool done_resizing) override;

  // AiService::Observer:
  void OnAvailabilityChanged() override;

  void OnWidthChanged();

  // The one of the space that the window shows.
  Conversation& GetConversation() const;
  // The page that's showing, or null if it can't be shared.
  tabs::TabInterface* GetPageToShare() const;

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<AiService> service_;
  bool is_open_ = false;
  int width_ = 0;
  std::optional<int> width_before_resizing_;

  // Loads its page the first time that it's open.
  raw_ptr<views::WebView> web_view_ = nullptr;
  raw_ptr<views::ResizeArea> resize_area_ = nullptr;

  tabs::TabHandle offered_tab_ = tabs::TabHandle::Null();

  base::RepeatingClosureList open_changed_callbacks_;
  base::RepeatingClosureList tab_offered_callbacks_;
  PrefChangeRegistrar pref_registrar_;
  base::ScopedObservation<AiService, AiService::Observer> service_observation_{
      this};
  ui::ScopedUnownedUserData<AiColumn> scoped_unowned_user_data_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AI_COLUMN_H_
