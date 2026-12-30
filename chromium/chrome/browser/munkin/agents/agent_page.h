// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_H_

#include <memory>
#include <string>
#include <string_view>

#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/page_driver.h"
#include "content/public/browser/javascript_dialog_manager.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/browser/web_contents_observer.h"
#include "url/gurl.h"

class Profile;

namespace munkin {

struct Space;

// A page that an agent has opened. It isn't a tab, and nobody sees it: it's in
// a window that never shows, because pages without one don't draw anything.
// What a page can ask of the person is answered here.
class AgentPage : public content::WebContentsDelegate,
                  public content::JavaScriptDialogManager,
                  public content::WebContentsObserver {
 public:
  class Owner {
   public:
    // Whether a page in `space` can be at `url`.
    virtual bool CanVisit(const std::string& space, const GURL& url) = 0;
    virtual bool CanAddPage() = 0;
    // Takes a page that `opener` has opened, and returns its id.
    virtual std::string AddOpenedPage(
        const AgentPage& opener,
        std::unique_ptr<content::WebContents> contents) = 0;
    // Destroys `page`.
    virtual void ClosePage(AgentPage* page) = 0;

   protected:
    virtual ~Owner() = default;
  };

  // `owner` has to live longer, and so do the ones that the contents open.
  AgentPage(Owner* owner,
            std::string id,
            std::string space,
            std::unique_ptr<content::WebContents> contents);
  AgentPage(const AgentPage&) = delete;
  AgentPage& operator=(const AgentPage&) = delete;
  ~AgentPage() override;

  // Returns contents with the sessions of `space`, for a new page.
  static std::unique_ptr<content::WebContents>
  CreateContents(Owner* owner, Profile* profile, const Space& space);

  const std::string& id() const { return id_; }
  // The id of the space.
  const std::string& space() const { return space_; }
  PageDriver& driver() { return *driver_; }

  // Returns what has happened since the last time, for the agent.
  base::ListValue TakeEvents();

  // Where it has last tried to go without being allowed, if it's after the last
  // call to ForgetBlockedUrl().
  const GURL& blocked_url() const { return blocked_url_; }
  void ForgetBlockedUrl() { blocked_url_ = GURL(); }

  // content::WebContentsDelegate:
  content::WebContents* OpenURLFromTab(
      content::WebContents* source,
      const content::OpenURLParams& params,
      base::OnceCallback<void(content::NavigationHandle&)> on_navigation)
      override;
  bool IsWebContentsCreationOverridden(
      content::RenderFrameHost* opener,
      content::SiteInstance* source_site_instance,
      content::mojom::WindowContainerType window_container_type,
      const GURL& opener_url,
      const std::string& frame_name,
      const GURL& target_url) override;
  void WebContentsCreated(content::WebContents* source_contents,
                          const content::GlobalRenderFrameHostId& opener_id,
                          const std::string& frame_name,
                          const GURL& target_url,
                          content::WebContents* new_contents) override;
  content::WebContents* AddNewContents(
      content::WebContents* source,
      std::unique_ptr<content::WebContents> new_contents,
      const GURL& target_url,
      WindowOpenDisposition disposition,
      const blink::mojom::WindowFeatures& window_features,
      bool user_gesture,
      bool* was_blocked) override;
  void CloseContents(content::WebContents* source) override;
  bool TakeFocus(content::WebContents* source, bool reverse) override;
  void CanDownload(const GURL& url,
                   const std::string& request_method,
                   base::OnceCallback<void(bool)> callback) override;
  bool HandleContextMenu(content::RenderFrameHost& render_frame_host,
                         const content::ContextMenuParams& params) override;
  content::JavaScriptDialogManager* GetJavaScriptDialogManager(
      content::WebContents* source) override;
  void RunFileChooser(content::RenderFrameHost* render_frame_host,
                      scoped_refptr<content::FileSelectListener> listener,
                      const blink::mojom::FileChooserParams& params) override;
  void EnumerateDirectory(content::WebContents* web_contents,
                          scoped_refptr<content::FileSelectListener> listener,
                          const base::FilePath& path) override;
  bool CanEnterFullscreenModeForTab(
      content::RenderFrameHost* requesting_frame) override;
  content::PreloadingEligibility IsPrerender2Supported(
      content::WebContents& web_contents,
      content::PreloadingTriggerType trigger_type) override;

  // content::JavaScriptDialogManager:
  void RunJavaScriptDialog(content::WebContents* web_contents,
                           content::RenderFrameHost* render_frame_host,
                           content::JavaScriptDialogType dialog_type,
                           const std::u16string& message_text,
                           const std::u16string& default_prompt_text,
                           DialogClosedCallback callback,
                           bool* did_suppress_message) override;
  void RunBeforeUnloadDialog(content::WebContents* web_contents,
                             content::RenderFrameHost* render_frame_host,
                             bool is_reload,
                             DialogClosedCallback callback) override;
  void CancelDialogs(content::WebContents* web_contents,
                     bool reset_state) override;

  // content::WebContentsObserver:
  void DidFinishNavigation(content::NavigationHandle* navigation) override;
  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override;

 private:
  class HiddenWindow;

  void AddEvent(std::string_view type, base::DictValue details = {});
  void OnBlocked(const GURL& url);

  const raw_ref<Owner> owner_;
  const std::string id_;
  const std::string space_;
  std::unique_ptr<HiddenWindow> window_;
  std::unique_ptr<content::WebContents> contents_;
  // Without it, the page would go slower, like the tabs that nobody sees.
  base::ScopedClosureRunner capturer_;
  std::unique_ptr<PageDriver> driver_;
  base::ListValue events_;
  GURL blocked_url_;
  base::WeakPtrFactory<AgentPage> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_H_
