// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentProgramsElement} from './agent_programs.js';

export function getHtml(this: AgentProgramsElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<settings-section page-title="$i18n{agentsPrograms}">
  <div class="cr-row first">
    <div class="flex cr-padded-text" aria-hidden="true">
      $i18n{agentsOn}
      <div class="cr-secondary-text">$i18n{agentsOnDescription}</div>
    </div>
    <cr-toggle id="on" aria-label="$i18n{agentsOn}"
        aria-description="$i18n{agentsOnDescription}"
        ?checked="${this.state!.isOn}" @change="${this.onToggleChange_}">
    </cr-toggle>
  </div>
  ${this.state!.programs.map(program => html`
    <cr-link-row class="hr" data-id="${program.id}" label="${program.name}"
        sub-label="${this.getDescription_(program)}"
        button-aria-description="${this.getEditLabel_(program)}"
        @click="${this.onProgramClick_}">
    </cr-link-row>
  `)}
  <div class="cr-row">
    <div class="flex cr-padded-text cr-secondary-text" role="status">
      ${this.message_}
      ${this.hasNoPrograms_() ? html`$i18n{agentsNoPrograms}` : ''}
    </div>
    <cr-button id="connect" @click="${this.onConnectClick_}">
      $i18n{agentsConnect}
    </cr-button>
  </div>
  ${this.state!.programs.length ? html`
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
  ` : ''}
</settings-section>
${this.isConnecting_ ? html`
  <settings-agent-connect-dialog .state="${this.state}"
      @close="${this.onConnectClose_}">
  </settings-agent-connect-dialog>
` : ''}
${this.getEdited_() ? html`
  <settings-agent-program-dialog .program="${this.getEdited_()!}"
      .profiles="${this.state!.profiles}" @close="${this.onProgramClose_}"
      @program-removed="${this.onProgramRemoved_}">
  </settings-agent-program-dialog>
` : ''}
<!--_html_template_end_-->`;
  // clang-format on
}
