// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_PAGE_DRIVER_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_PAGE_DRIVER_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/containers/span.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "components/actor/public/mojom/actor_types.mojom-shared.h"
#include "components/optimization_guide/content/browser/page_content_proto_provider.h"
#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/gfx/geometry/rect.h"
#include "url/gurl.h"

namespace content {
class RenderFrameHost;
}  // namespace content

namespace page_content_annotations {
class PageSettledMonitor;
}  // namespace page_content_annotations

namespace munkin {

// Why something didn't work, for the AI.
struct PageError {
  // Like "stale_ref".
  std::string code;
  // What it can do about it.
  std::string message;
};

struct ClickAction {
  bool is_right = false;
  bool is_double = false;
};

struct TypeAction {
  std::string text;
  // Whether it goes after what there is.
  bool appends = false;
  // Whether to press Enter after it.
  bool submits = false;
};

struct SelectAction {
  std::string option;
  // Whether `option` is what the page calls it, instead of its text.
  bool is_value = false;
};

struct ScrollAction {
  enum class Direction { kUp, kDown, kLeft, kRight };
  enum class Amount { kPixels, kPage, kEnd };

  Direction direction = Direction::kDown;
  Amount amount = Amount::kPage;
  int pixels = 0;
};

struct HoverAction {};

// Presses a key where the focus is.
struct KeyAction {
  // One of GetPageKeys().
  std::string key;
};

using PageAction = std::variant<ClickAction,
                                TypeAction,
                                SelectAction,
                                ScrollAction,
                                HoverAction,
                                KeyAction>;

// How a page is seen and used from the browser. The page gets events like the
// ones of a person, and not scripts. This is the only thing that knows which
// parts of Chromium do it: they change often.
//
// It can only do one thing at a time, except for describing the page. If it
// goes away, the callbacks may not run.
class PageDriver : public content::WebContentsObserver {
 public:
  // Returns whether the agent can see and use what a page or a frame at a URL
  // has.
  using DecideCallback = base::RepeatingCallback<SiteDecision(const GURL& url)>;
  using DescribeCallback = base::OnceCallback<void(std::optional<PageTree>)>;
  // Without an error, it has worked.
  using DoneCallback = base::OnceCallback<void(std::optional<PageError>)>;
  // A JPEG, or no value if it isn't possible.
  using PictureCallback =
      base::OnceCallback<void(std::optional<std::vector<uint8_t>>)>;

  PageDriver(content::WebContents* contents, DecideCallback decide);
  PageDriver(const PageDriver&) = delete;
  PageDriver& operator=(const PageDriver&) = delete;
  ~PageDriver() override;

  // Returns the site that a document of the last description is from, or an
  // empty one if it's gone.
  GURL GetSite(const std::string& document) const;

  PageRefs& refs() { return refs_; }

  // Runs `task` after the ones that came before. The next one waits until this
  // one destroys what it gets.
  using Task = base::OnceCallback<void(base::ScopedClosureRunner done)>;
  void Enqueue(Task task);

  // Runs `callback` with what the page has now, or no value if it doesn't
  // answer.
  void Describe(DescribeCallback callback);

  // Runs `callback` with where the element with the number `ref` is now, from
  // the corner of the page in view, or no value if it isn't there.
  void Find(int ref,
            base::OnceCallback<void(std::optional<gfx::Rect>)> callback);
  // The bounds of an element are in pixels of the screen, and the page in view
  // isn't.
  gfx::Rect ToView(const gfx::Rect& bounds) const;

  // Runs `callback` once the page has settled, if it's loading.
  void WaitIfLoading(base::OnceClosure callback);

  // Loads `url`, or goes `offset` pages forward or back, or loads the page
  // again if it's 0. Runs `callback` once it has settled.
  void Navigate(const GURL& url, DoneCallback callback);
  void Navigate(int offset, DoneCallback callback);
  // Has to be called when the page doesn't let Navigate() leave it.
  void OnNavigationRefused();

  // Does it with the element at `node`, which has to be from the last
  // description, and waits until the page settles. `node` is null for keys, and
  // to scroll all the page.
  void Act(const PageNode* node,
           const PageAction& action,
           DoneCallback callback);

  // Takes a picture of what's in view, or only of `bounds`, with `hidden`
  // covered. The page doesn't notice, even if nobody is seeing it.
  void TakePicture(std::optional<gfx::Rect> bounds,
                   std::vector<gfx::Rect> hidden,
                   PictureCallback callback);

  // While it's held, the page waits for the person, and it can take as long as
  // they do.
  void SetHeld(bool is_held);
  // Ends what the agent is doing with `error`, if there's something. The page
  // may go on.
  void Interrupt(const PageError& error);

  // content::WebContentsObserver:
  void DidFinishNavigation(content::NavigationHandle* navigation) override;
  void RenderFrameHostChanged(content::RenderFrameHost* old_host,
                              content::RenderFrameHost* new_host) override;
  void RenderFrameDeleted(content::RenderFrameHost* host) override;

 private:
  using Settling = page_content_annotations::PageSettledMonitor;
  struct Invocation;

  void RunNextTask();

  bool IsAllowed(content::RenderFrameHost* host) const;
  void OnDescribed(int description,
                   optimization_guide::AIPageContentResultOrError result);

  void StartToNavigate(DoneCallback callback);
  void CheckNavigation();
  void FinishNavigation(std::optional<PageError> error);

  // `has_done_something` is whether the page may be changing, even if it hasn't
  // worked.
  void OnActed(actor::mojom::ActionResultCode code, bool has_done_something);
  void OnFrameGone(content::GlobalRenderFrameHostId host);
  void StartActionTimer();
  void StartNavigationTimer();

  void PressKey(std::string_view name, DoneCallback callback);
  void Focus();

  // Returns what notices the changes in `frame`, which are about to start.
  static std::unique_ptr<Settling> PrepareToSettle(
      content::RenderFrameHost* frame);
  // Runs `callback` when nothing changes in the page anymore, or after a while.
  void Settle(std::unique_ptr<Settling> settling, base::OnceClosure callback);

  void CopyPicture(std::optional<gfx::Rect> bounds,
                   std::vector<gfx::Rect> hidden,
                   PictureCallback callback,
                   std::optional<bool> is_drawn);

  const DecideCallback decide_;
  PageRefs refs_;
  std::map<std::string, content::WeakDocumentPtr, std::less<>> documents_;
  // Who waits for a description, by its number.
  std::map<int, base::RepeatingCallback<void(std::optional<PageTree>)>>
      describing_;
  int last_description_ = 0;
  base::circular_deque<Task> tasks_;
  bool is_busy_ = false;
  bool is_held_ = false;

  DoneCallback navigation_callback_;
  base::OneShotTimer navigation_timer_;

  std::unique_ptr<Invocation> invocation_;
  std::unique_ptr<Settling> settling_;

  base::WeakPtrFactory<PageDriver> weak_factory_{this};
};

base::span<const std::string_view> GetPageKeys();

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_PAGE_DRIVER_H_
