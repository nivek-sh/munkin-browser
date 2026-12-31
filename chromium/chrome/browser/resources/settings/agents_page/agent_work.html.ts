// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentWorkElement} from './agent_work.js';

export function getHtml(this: AgentWorkElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<settings-section page-title="$i18n{agentsWork}">
  <div class="cr-row first">
    <div class="flex cr-padded-text" aria-hidden="true">
      $i18n{agentsMaxAgents}
      <div class="cr-secondary-text">$i18n{agentsMaxAgentsDescription}</div>
    </div>
    <select id="maxAgents" class="md-select" aria-label="$i18n{agentsMaxAgents}"
        aria-description="$i18n{agentsMaxAgentsDescription}"
        @change="${this.onMaxAgentsChange_}">
      ${this.getNumbers_().map(number => html`
        <option value="${number}"
            ?selected="${this.state!.maxAgents === number}">
          ${number}
        </option>
      `)}
    </select>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text" aria-hidden="true">
      $i18n{agentsLastWindow}
    </div>
    <select id="lastWindow" class="md-select"
        aria-label="$i18n{agentsLastWindow}"
        @change="${this.onLastWindowChange_}">
      <option value="ask" ?selected="${this.state!.lastWindow === 'ask'}">
        $i18n{agentsLastWindowAsk}
      </option>
      <option value="keep" ?selected="${this.state!.lastWindow === 'keep'}">
        $i18n{agentsLastWindowKeep}
      </option>
      <option value="stop" ?selected="${this.state!.lastWindow === 'stop'}">
        $i18n{agentsLastWindowStop}
      </option>
    </select>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text">
      <div aria-hidden="true">$i18n{agentsStopShortcut}</div>
      <div class="cr-secondary-text">$i18n{agentsStopShortcutDescription}</div>
      <div id="error" role="status">${this.error_}</div>
    </div>
    <cr-shortcut-input id="shortcut" .shortcut="${this.shortcut_}"
        input-aria-label="$i18n{agentsStopShortcut}"
        edit-button-aria-label="$i18n{agentsStopShortcutEdit}"
        clear-button-aria-label="$i18n{agentsStopShortcutClear}"
        @shortcut-updated="${this.onShortcutUpdated_}"
        @input-capture-change="${this.onInputCaptureChange_}">
    </cr-shortcut-input>
  </div>
</settings-section>
<!--_html_template_end_-->`;
  // clang-format on
}
