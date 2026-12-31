// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentRunElement} from './agent_run.js';
import {RunTab} from './agent_run.js';

export function getHtml(this: AgentRunElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<settings-subpage .pageTitle="${this.getTitle_()}"
    route-path="${this.routePath}">
  ${this.isGone_() ? html`
    <div class="none cr-secondary-text">$i18n{agentsHistoryGone}</div>
  ` : ''}
  ${this.run_ ? html`
    <div id="about" class="cr-secondary-text">
      ${this.run_.time}
      ${this.run_.profile ? html`<br>${this.getProfile_()}` : ''}
      ${this.run_.isWorking ? html`
        <br><span class="working">$i18n{agentsHistoryWorking}</span>
      ` : ''}
    </div>
    <cr-tabs .tabNames="${this.getTabs_()}" .selected="${this.tab_}"
        @selected-changed="${this.onSelectedChanged_}">
    </cr-tabs>
    ${this.tab_ === RunTab.STEPS ? html`
      ${this.canChooseSteps_() || this.site_ ? html`
        <div id="tools">
          ${this.canChooseSteps_() ? html`
            <div id="which" role="group" aria-label="$i18n{agentsHistoryWhich}">
              <button id="allSteps" aria-pressed="${!this.isNotableOnly_}"
                  @click="${this.onAllClick_}">
                ${this.getAllStepsText_()}
              </button>
              <button id="notable" aria-pressed="${this.isNotableOnly_}"
                  @click="${this.onNotableClick_}">
                ${this.getNotableText_()}
              </button>
            </div>
          ` : ''}
          ${this.site_ ? html`
            <div class="filter">
              <span>${this.getSiteFilter_()}</span>
              <cr-icon-button id="everySite" iron-icon="cr:close"
                  title="$i18n{agentsHistoryEverySite}"
                  @click="${this.onEverySiteClick_}">
              </cr-icon-button>
            </div>
          ` : ''}
        </div>
      ` : ''}
      ${this.getGroups_().map(({site, steps}) => html`
        <div class="group">
          ${site ? html`
            <h2>
              ${site.label}
              ${site.spaceName ? html`
                <span class="space cr-secondary-text"
                    style="${this.getColor_(site)}"
                    >${site.spaceName}</span>
              ` : ''}
            </h2>
            <settings-agent-site-state .state="${site.state}">
            </settings-agent-site-state>
            <cr-icon-button class="menu" iron-icon="cr:more-vert"
                data-place="${site.place}" aria-haspopup="menu"
                title="${this.getSiteMenuLabel_(site)}"
                @click="${this.onMenuClick_}">
            </cr-icon-button>
          ` : html`
            <h2 class="cr-secondary-text">$i18n{agentsHistoryNoSite}</h2>
          `}
        </div>
        <ol>
          ${steps.map((step, i) => html`
            <li>
              <span class="time cr-secondary-text">
                ${this.getTime_(steps, i)}
              </span>
              ${step.kind === 'question' ? html`
                <span class="mark question" role="img"
                    aria-label="$i18n{agentsHistoryQuestion}">?</span>
              ` : ''}
              ${step.kind === 'allowed' ? html`
                <span class="mark question" role="img"
                    aria-label="$i18n{agentsHistoryFull}">✓</span>
              ` : ''}
              ${step.kind === 'failure' ? html`
                <span class="mark failure" role="img"
                    aria-label="$i18n{agentsHistoryFailure}">!</span>
              ` : ''}
              ${step.kind === 'file' ? html`
                <span class="mark" role="img"
                    aria-label="$i18n{agentsHistoryFile}">↑</span>
              ` : ''}
              ${!step.kind ? html`<span></span>` : ''}
              <span class="what" ?question="${step.kind === 'question'}">
                <span class="text">${step.text}</span>
                ${step.result ? html`
                  <span class="result cr-secondary-text">${step.result}</span>
                ` : ''}
                ${step.error ? html`
                  <span class="error">${step.error}</span>
                ` : ''}
              </span>
            </li>
          `)}
        </ol>
      `)}
      ${!this.getGroups_().length ? html`
        <div class="none cr-secondary-text">
          $i18n{agentsHistoryNothingNotable}
        </div>
      ` : ''}
      ${this.countLeft_() > 0 ? html`
        <div class="more">
          <cr-button id="rest" @click="${this.onRestClick_}">
            ${this.getRestText_()}
          </cr-button>
        </div>
      ` : ''}
    ` : html`
      <settings-agent-sites .sites="${this.run_.sites}"
          .colors="${this.getColors_()}" @see-site="${this.onSeeSite_}">
      </settings-agent-sites>
    `}
  ` : ''}
</settings-subpage>
<settings-agent-site-menu id="menu"></settings-agent-site-menu>
<!--_html_template_end_-->`;
  // clang-format on
}
