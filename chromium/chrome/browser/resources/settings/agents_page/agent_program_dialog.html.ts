// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentProgramDialogElement} from './agent_program_dialog.js';

export function getHtml(this: AgentProgramDialogElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<cr-dialog id="dialog" show-on-attach>
  <div slot="title">${this.getTitle_()}</div>
  <div slot="body">
    <cr-input id="name" label="$i18n{agentsName}" maxlength="40"
        .value="${this.name_}" @value-changed="${this.onNameValueChanged_}">
    </cr-input>
    <div class="field">
      <div aria-hidden="true">$i18n{agentsUsualProfile}</div>
      <select id="profile" class="md-select"
          aria-label="$i18n{agentsUsualProfile}" .value="${this.profile_}"
          @change="${this.onProfileChange_}">
        ${this.profiles.map(profile => html`
          <option value="${profile.id}"
              ?selected="${profile.id === this.profile_}">
            ${profile.name}
          </option>
        `)}
      </select>
    </div>
    ${this.getOthers_().length ? html`
      <div id="others">$i18n{agentsOtherProfiles}</div>
      ${this.getOthers_().map(profile => html`
        <cr-checkbox data-id="${profile.id}"
            ?checked="${this.otherProfiles_.includes(profile.id)}"
            @checked-changed="${this.onOtherCheckedChanged_}">
          ${profile.name}
        </cr-checkbox>
      `)}
      <p class="cr-secondary-text">$i18n{agentsOtherProfilesHelp}</p>
    ` : ''}
    <div class="field">
      <div aria-hidden="true">$i18n{agentsMode}</div>
      <select id="mode" class="md-select" aria-label="$i18n{agentsMode}"
          aria-describedby="modeHelp" .value="${this.mode_}"
          @change="${this.onModeChange_}">
        ${this.getModes_().map(mode => html`
          <option value="${mode.value}"
              ?selected="${mode.value === this.mode_}">
            ${mode.text}
          </option>
        `)}
      </select>
    </div>
    <p id="modeHelp" class="cr-secondary-text"
        ?warning="${this.isModeWarning_()}">
      ${this.getModeHelp_()}
    </p>
    <div class="field">
      <div aria-hidden="true">$i18n{agentsPlace}</div>
      <select id="askPlace" class="md-select" aria-label="$i18n{agentsPlace}"
          aria-describedby="askPlaceHelp" .value="${this.askPlace_}"
          @change="${this.onAskPlaceChange_}">
        ${this.getAskPlaces_().map(place => html`
          <option value="${place.value}"
              ?selected="${place.value === this.askPlace_}">
            ${place.text}
          </option>
        `)}
      </select>
    </div>
    <p id="askPlaceHelp" class="cr-secondary-text"
        ?warning="${this.isAskPlaceWarning_()}">
      ${this.getAskPlaceHelp_()}
    </p>
    ${this.program!.openers.map(opener => html`
      <div class="opener cr-secondary-text">${this.getOpenerText_(opener)}</div>
    `)}
  </div>
  <div slot="button-container">
    <cr-button id="remove" @click="${this.onRemoveClick_}">
      $i18n{agentsRemoveProgram}
    </cr-button>
    <cr-button id="done" class="action-button"
        ?disabled="${!this.name_.trim()}" @click="${this.onDoneClick_}">
      $i18n{agentsDone}
    </cr-button>
  </div>
</cr-dialog>
<!--_html_template_end_-->`;
  // clang-format on
}
