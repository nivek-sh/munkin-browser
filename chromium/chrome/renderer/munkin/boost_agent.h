// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_RENDERER_MUNKIN_BOOST_AGENT_H_
#define CHROME_RENDERER_MUNKIN_BOOST_AGENT_H_

#include <string>

#include "chrome/common/munkin/boost_agent.mojom.h"
#include "content/public/renderer/render_frame_observer.h"
#include "content/public/renderer/render_frame_observer_tracker.h"
#include "mojo/public/cpp/bindings/associated_receiver_set.h"
#include "mojo/public/cpp/bindings/pending_associated_receiver.h"

namespace munkin {

// Changes how the pages of a main frame look. It deletes itself with the frame.
class BoostAgent : public content::RenderFrameObserver,
                   public content::RenderFrameObserverTracker<BoostAgent>,
                   public mojom::BoostAgent {
 public:
  explicit BoostAgent(content::RenderFrame* render_frame);
  BoostAgent(const BoostAgent&) = delete;
  BoostAgent& operator=(const BoostAgent&) = delete;
  ~BoostAgent() override;

  // Loads the filters of the style before the page needs them. It has to be
  // called when the document starts and scripts can already run.
  void LoadFilters();

 private:
  // content::RenderFrameObserver:
  void DidCreateDocumentElement() override;
  void DidDispatchDOMContentLoadedEvent() override;
  void DidFinishLoad() override;
  void DidFinishSameDocumentNavigation() override;
  void OnDestruct() override;

  // mojom::BoostAgent:
  void SetStyle(const std::string& css,
                float text_zoom,
                bool needs_background,
                bool is_for_next_document) override;
  void RunScript(const std::u16string& script,
                 RunScriptCallback callback) override;

  void Bind(mojo::PendingAssociatedReceiver<mojom::BoostAgent> receiver);
  void Apply();
  void UpdateBackground();

  std::string css_;
  float text_zoom_ = 1;
  bool needs_background_ = false;
  // Whether the document has a style that may have to be replaced.
  bool has_style_ = false;
  bool has_background_ = false;
  mojo::AssociatedReceiverSet<mojom::BoostAgent> receivers_;
};

}  // namespace munkin

#endif  // CHROME_RENDERER_MUNKIN_BOOST_AGENT_H_
