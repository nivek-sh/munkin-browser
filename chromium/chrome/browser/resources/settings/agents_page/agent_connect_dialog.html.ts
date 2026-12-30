// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentConnectDialogElement} from './agent_connect_dialog.js';

export function getHtml(this: AgentConnectDialogElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<cr-dialog id="dialog" show-on-attach ?no-cancel="${this.isConnecting_}">
  <div slot="title">$i18n{agentsConnect}</div>
  <div slot="body">
    ${this.result_ ? html`
      <div id="result" role="status">${this.getResultText_()}</div>
      ${this.result_.command ? html`
        <div class="code">
          <code id="command">${this.result_.command}</code>
          <cr-button data-text="${this.result_.command}"
              @click="${this.onCopyClick_}">
            ${this.getCopyLabel_(this.result_.command)}
          </cr-button>
        </div>
        ${this.result_.json ? html`
          <div>$i18n{agentsOrJson}</div>
          <div class="code">
            <code id="json">${this.result_.json}</code>
            <cr-button data-text="${this.result_.json}"
                @click="${this.onCopyClick_}">
              ${this.getCopyLabel_(this.result_.json)}
            </cr-button>
          </div>
        ` : ''}
        <p class="cr-secondary-text">$i18n{agentsKeyOnce}</p>
      ` : ''}
    ` : html`
      <div class="field">
        <div aria-hidden="true">$i18n{agentsProvider}</div>
        <select id="kind" class="md-select"
            aria-label="$i18n{agentsProvider}" autofocus
            ?disabled="${this.isConnecting_}" .value="${this.kind_}"
            @change="${this.onKindChange_}">
          ${this.state!.installed.map(program => html`
            <option value="${program.id}"
                ?selected="${program.id === this.kind_}">
              ${program.name}
            </option>
          `)}
          <option value="" ?selected="${!this.kind_}">
            $i18n{agentsOtherProgram}
          </option>
        </select>
      </div>
      ${!this.kind_ ? html`
        <cr-input id="name" label="$i18n{agentsName}" maxlength="40"
            ?disabled="${this.isConnecting_}" .value="${this.name_}"
            @value-changed="${this.onNameValueChanged_}">
        </cr-input>
      ` : ''}
      <div class="field">
        <div aria-hidden="true">$i18n{agentsUsualProfile}</div>
        <select id="profile" class="md-select"
            aria-label="$i18n{agentsUsualProfile}"
            ?disabled="${this.isConnecting_}" .value="${this.profile_}"
            @change="${this.onProfileChange_}">
          ${this.state!.profiles.map(profile => html`
            <option value="${profile.id}"
                ?selected="${profile.id === this.profile_}">
              ${profile.name}
            </option>
          `)}
        </select>
      </div>
      ${this.isProfileEmpty_() ? html`
        <p class="cr-secondary-text">$i18n{agentsProfileIsEmpty}</p>
      ` : ''}
      <p class="cr-secondary-text">$i18n{agentsModelInProgram}</p>
      <p class="cr-secondary-text">$i18n{agentsSends}</p>
      <div role="status">
        ${this.isConnecting_ ? this.getConnectingText_() : ''}
      </div>
    `}
  </div>
  <div slot="button-container">
    ${this.result_ ? html`
      <cr-button id="done" class="action-button"
          @click="${this.onCloseClick_}">
        $i18n{agentsDone}
      </cr-button>
    ` : html`
      <cr-button class="cancel-button" ?disabled="${this.isConnecting_}"
          @click="${this.onCloseClick_}">
        $i18n{cancel}
      </cr-button>
      <cr-button id="connect" class="action-button"
          ?disabled="${this.isConnecting_ || !this.name_.trim()}"
          @click="${this.onConnectClick_}">
        $i18n{agentsConnectButton}
      </cr-button>
    `}
  </div>
</cr-dialog>
<!--_html_template_end_-->`;
  // clang-format on
}
