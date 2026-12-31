// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {SettingsAgentsPageIndexElement} from './agents_page_index.js';

export function getHtml(this: SettingsAgentsPageIndexElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<cr-view-manager id="viewManager" class="cr-centered-card-container"
    ?show-all="${this.shouldShowAll}">
  <div slot="view" id="programs">
    ${this.state_ ? html`
      <settings-agent-programs .state="${this.state_}">
      </settings-agent-programs>
    ` : ''}
  </div>
  <div slot="view" id="profiles">
    ${this.state_ ? html`
      <settings-agent-profiles .state="${this.state_}">
      </settings-agent-profiles>
    ` : ''}
  </div>
  <div slot="view" id="work">
    ${this.state_ ? html`
      <settings-agent-work .state="${this.state_}"></settings-agent-work>
    ` : ''}
  </div>
  <settings-agent-history-card slot="view" id="history"
      .state="${this.state_}">
  </settings-agent-history-card>
  <div slot="view" id="blocked">
    ${this.state_ ? html`
      <settings-section page-title="$i18n{agentsBlockedSites}">
        <div id="blockedSites">
          <div class="cr-secondary-text">$i18n{agentsBlockedSitesHelp}</div>
          <settings-agent-site-list label="$i18n{agentsBlockedSites}"
              .sites="${this.state_.blockedSites}"
              .labels="${this.state_.labels}"
              @sites-changed="${this.onBlockedSitesChanged_}">
          </settings-agent-site-list>
        </div>
      </settings-section>
    ` : ''}
  </div>
  <settings-agent-history slot="view" id="historyPage"
      data-parent-view-id="history" .state="${this.state_}"
      route-path="${this.routes_.AGENTS_HISTORY.path}">
  </settings-agent-history>
  <settings-agent-run slot="view" id="runPage" data-parent-view-id="history"
      .state="${this.state_}" route-path="${this.routes_.AGENTS_RUN.path}">
  </settings-agent-run>
</cr-view-manager>
<!--_html_template_end_-->`;
  // clang-format on
}
