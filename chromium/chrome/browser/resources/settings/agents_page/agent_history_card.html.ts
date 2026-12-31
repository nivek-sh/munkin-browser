// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentHistoryCardElement} from './agent_history_card.js';

export function getHtml(this: AgentHistoryCardElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${this.state ? html`
  <settings-section page-title="$i18n{agentsHistory}">
    <cr-link-row id="see" label="$i18n{agentsHistorySee}"
        sub-label="$i18n{agentsHistorySeeDescription}"
        @click="${this.onSeeClick_}">
    </cr-link-row>
    <div class="cr-row">
      <div class="flex cr-padded-text" aria-hidden="true">
        $i18n{agentsHistoryKeep}
        <div class="cr-secondary-text">
          ${this.state.daysToKeep ? html`$i18n{agentsHistoryKeepDescription}` :
                                    html`$i18n{agentsHistoryKeepOff}`}
        </div>
      </div>
      <select id="daysToKeep" class="md-select"
          aria-label="$i18n{agentsHistoryKeep}" @change="${this.onDaysChange_}">
        ${this.getOptions_().map(option => html`
          <option value="${option.days}"
              ?selected="${this.state!.daysToKeep === option.days}">
            ${option.name}
          </option>
        `)}
      </select>
    </div>
  </settings-section>
` : ''}
<!--_html_template_end_-->`;
  // clang-format on
}
