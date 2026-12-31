// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_H_

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/page_driver.h"
#include "chrome/browser/munkin/agents/page_guard.h"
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
  class Owner : public PageGuard::Delegate {
   public:
    virtual bool CanAddPage() = 0;
    // Whether the person can allow a download.
    virtual bool CanAskToDownload() = 0;
    // Asks the person what `page` asks, and runs `callback` with whether they
    // say yes.
    virtual void AskAboutDialog(
        AgentPage& page,
        const std::string& text,
        PageGuard::Delegate::AnswerCallback callback) = 0;
    // Whether the program is asking the person now, so its tools can wait.
    virtual bool IsAskingInProgram() = 0;
    // Forgets what the person hasn't answered about `page`.
    virtual void ForgetQuestions(const AgentPage& page) = 0;
    // Takes a page that `opener` has opened, and returns its id.
    virtual std::string AddOpenedPage(
        const AgentPage& opener,
        std::unique_ptr<content::WebContents> contents) = 0;
    // Destroys `page`.
    virtual void ClosePage(AgentPage* page) = 0;
    // `page` wants to close.
    virtual void OnPageDone(AgentPage* page) = 0;
    // Nobody has used `page` in a while. It may destroy it.
    virtual void OnPageAsleep(AgentPage* page) = 0;

    // Whether the person is seeing what the agent does.
    virtual bool IsWatched() = 0;
    // A page is somewhere else, or its title is another one.
    virtual void OnPageChanged() = 0;

   protected:
    ~Owner() override = default;
  };

  // What a page needs while the person uses it, which would show something.
  class Helper {
   public:
    virtual void RunFileChooser(
        content::RenderFrameHost* render_frame_host,
        scoped_refptr<content::FileSelectListener> listener,
        const blink::mojom::FileChooserParams& params) = 0;
    virtual content::JavaScriptDialogManager* GetDialogManager() = 0;
    // `contents` are going somewhere else, so no window can have them.
    virtual void LetGo(content::WebContents* contents) = 0;

   protected:
    virtual ~Helper() = default;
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
  // Prepares `contents` that are from a tab of the person in `space`.
  static void PrepareTaken(Owner* owner,
                           const std::string& space,
                           content::WebContents* contents);

  const std::string& id() const { return id_; }
  // The id of the space.
  const std::string& space() const { return space_; }
  PageDriver& driver() { return *driver_; }
  base::WeakPtr<AgentPage> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

  // The agent or the person need the page now. The ones that nobody uses in a
  // while stop drawing.
  void Use();

  // Lets the person use the page, with the help of `helper`, which has to live
  // longer. The agent can't in the meantime. The view of the contents can go to
  // a window after it, and it has to be out of it before TakeBack().
  void GiveToPerson(Helper* helper);
  void TakeBack();
  // Returns null if the agent is who uses it.
  Helper* helper() const { return helper_; }
  // Returns the contents, to do anything with them. Then this can't be used
  // anymore.
  std::unique_ptr<content::WebContents> ReleaseContents();

  // Returns what has happened since the last time, for the agent.
  base::ListValue TakeEvents();

  // Something in the page waits for the person until the result is gone. In the
  // meantime it can't do anything else.
  base::ScopedClosureRunner Hold();
  // Returns why the agent has to wait to use the page, or nothing if it can.
  std::optional<PageError> GetReasonToWait() const;
  // Runs `callback` once the agent can use the page, or after a while.
  void WaitUntilFree(base::OnceClosure callback);

  // Where it has last tried to go without being allowed, and whether it has
  // tried to download something, after the last call to StartWatching().
  const GURL& blocked_url() const { return blocked_url_; }
  bool has_downloaded() const { return has_downloaded_; }
  void StartWatching();
  void OnBlocked(const GURL& url, bool is_form);
  void OnDownload(const GURL& url,
                  const base::FilePath& name,
                  std::string_view result);

  // The person has just allowed something here, which can send a form.
  void SetApproved() { approval_time_ = base::TimeTicks::Now(); }
  bool IsApproved() const;

  // Gives `file` to the page if it asks for one. Returns whether it has, when
  // it stops waiting for it.
  void ExpectFileChooser(const base::FilePath& file);
  bool StopExpectingFileChooser();

  // content::WebContentsDelegate:
  void NavigationStateChanged(content::WebContents* source,
                              content::InvalidateTypes changed_flags) override;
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
  void Release();
  // Lets the ones that wait go on, if they can.
  void StopWaitingIfFree();
  void Wake();
  void Sleep();
  // It has been waiting for the person for a while.
  void OnHeldForLong();
  void StopWaiting(int waiter);
  void OnDialogAnswered(const std::string& text, bool is_accepted);

  const raw_ref<Owner> owner_;
  const std::string id_;
  const std::string space_;
  std::unique_ptr<HiddenWindow> window_;
  std::unique_ptr<content::WebContents> contents_;
  // Without it, the page goes slower, like the tabs that nobody sees.
  base::ScopedClosureRunner capturer_;
  std::unique_ptr<PageDriver> driver_;
  base::ListValue events_;
  GURL blocked_url_;
  bool has_downloaded_ = false;
  base::TimeTicks approval_time_;

  bool is_asleep_ = false;
  base::OneShotTimer sleep_timer_;

  // Null if the agent is who uses it.
  raw_ptr<Helper> helper_ = nullptr;

  // How many things wait for the person.
  int holds_ = 0;
  // To end what the agent is doing if they take long.
  base::OneShotTimer hold_timer_;
  // Each one with its id.
  std::map<int, base::OnceClosure> waiters_;
  int last_waiter_ = 0;
  // Until the question about a download that is starting is there.
  base::ScopedClosureRunner download_hold_;
  base::OneShotTimer download_timer_;

  // Null if no dialog waits for the person.
  DialogClosedCallback dialog_callback_;
  base::FilePath expected_file_;
  bool has_given_file_ = false;
  base::WeakPtrFactory<AgentPage> weak_factory_{this};
};

// Why the agent can't go on while a page waits for the person, or while they
// use it.
PageError MakeHeldError();
PageError MakeInControlError();

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PAGE_H_
