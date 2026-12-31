// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentSitesElement} from './agent_sites.js';

export function getHtml(this: AgentSitesElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${this.canChoose_() ? html`
  <div id="tools">
    <cr-checkbox id="all" ?checked="${this.areAllChosen_()}"
        @change="${this.onAllChange_}">
      ${this.getChosenText_()}
    </cr-checkbox>
    ${this.getChosen_().length ? html`
      <cr-button id="chosen" aria-haspopup="menu"
          @click="${this.onChosenClick_}">
        $i18n{agentsHistoryWithChosen}
      </cr-button>
    ` : ''}
    ${this.canSearch_() ? html`
      <cr-search-field id="search" label="$i18n{agentsHistorySearch}"
          clear-label="$i18n{clearSearch}"
          @search-changed="${this.onSearchChanged_}">
      </cr-search-field>
    ` : ''}
  </div>
` : ''}
${!this.sites.length ? html`
  <div class="none cr-secondary-text">$i18n{agentsHistoryNoSites}</div>
` : ''}
${this.sites.length && !this.getShown_().length ? html`
  <div class="none cr-secondary-text">${this.getNotFoundText_()}</div>
` : ''}
${this.getShown_().map((site, i) => html`
  <div class="site">
    ${this.canChoose_() ? html`
      <cr-checkbox data-index="${i}" ?checked="${this.isChosen_(site)}"
          aria-label="${this.getSiteText_('agentsHistoryChoose', site)}"
          @change="${this.onSiteChange_}">
      </cr-checkbox>
    ` : ''}
    <button class="see" data-index="${i}"
        title="${this.getSiteText_('agentsHistorySeeThere', site)}"
        @click="${this.onSeeClick_}">
      <span class="label">${site.label}</span>
      <span class="cr-secondary-text">
        ${site.spaceName ? html`
          <span class="space" style="${this.getColor_(site)}"
              >${site.spaceName}</span>
          ·
        ` : ''}
        ${site.summary}
      </span>
    </button>
    <settings-agent-site-state .state="${site.state}">
    </settings-agent-site-state>
    <cr-icon-button class="menu" iron-icon="cr:more-vert" data-index="${i}"
        aria-haspopup="menu"
        title="${this.getSiteText_('agentsHistorySiteMenu', site)}"
        @click="${this.onMenuClick_}">
    </cr-icon-button>
  </div>
`)}
<settings-agent-site-menu id="menu"
    @site-state-changed="${this.onSiteStateChanged_}">
</settings-agent-site-menu>
<!--_html_template_end_-->`;
  // clang-format on
}
