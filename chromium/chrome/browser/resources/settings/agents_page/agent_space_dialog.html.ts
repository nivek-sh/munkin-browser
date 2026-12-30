// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentSpaceDialogElement} from './agent_space_dialog.js';

export function getHtml(this: AgentSpaceDialogElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<cr-dialog id="dialog" show-on-attach ignore-enter-key>
  <div slot="title" id="title">
    <div id="color" style="background-color: ${this.space!.color}"></div>
    ${this.getTitle_()}
  </div>
  <div slot="body">
    <h2>
      ${this.getAllowedTitle_()} (${this.getPermissions_().allowed.length})
    </h2>
    <div class="cr-secondary-text">$i18n{agentsSitesHelp}</div>
    <settings-agent-site-list id="allowed" is-allowed
        label="${this.getAllowedTitle_()}" .labels="${this.labels}"
        .sites="${this.getPermissions_().allowed}"
        .otherSites="${this.getPermissions_().blocked}"
        @sites-changed="${this.onAllowedSitesChanged_}">
    </settings-agent-site-list>

    <h2>$i18n{agentsOtherSites}</h2>
    <settings-agent-choice id="otherSites" label="$i18n{agentsOtherSites}"
        .options="${this.getOtherSitesOptions_()}"
        value="${this.getPermissions_().asks ? 'ask' : 'block'}"
        @choice-changed="${this.onOtherSitesChoiceChanged_}">
    </settings-agent-choice>

    <h2>
      ${this.getBlockedTitle_()} (${this.getPermissions_().blocked.length})
    </h2>
    <div class="cr-secondary-text">$i18n{agentsNeverHelp}</div>
    <settings-agent-site-list id="blocked"
        label="${this.getBlockedTitle_()}" .labels="${this.labels}"
        .sites="${this.getPermissions_().blocked}"
        .otherSites="${this.getPermissions_().allowed}"
        @sites-changed="${this.onBlockedSitesChanged_}">
    </settings-agent-site-list>

    ${this.canAct_() ? html`
      <h2>$i18n{agentsSessions}</h2>
      ${this.hasOwnContainer_() ? html`
        <div class="cr-secondary-text">$i18n{agentsSessionsOwn}</div>
      ` : html`
        <settings-agent-choice id="sessions" label="$i18n{agentsSessions}"
            .options="${this.getSessionsOptions_()}"
            value="${this.getPermissions_().requires_container ? 'container' :
                                                            'space'}"
            @choice-changed="${this.onSessionsChoiceChanged_}">
        </settings-agent-choice>
        <div id="sessionsText" class="cr-secondary-text"
            ?warning="${this.isSessionsTextWarning_()}">
          ${this.getSessionsText_()}
        </div>
      `}
    ` : ''}
  </div>
  <div slot="button-container">
    <cr-button id="done" class="action-button" @click="${this.onDoneClick_}">
      $i18n{agentsDone}
    </cr-button>
  </div>
</cr-dialog>
<!--_html_template_end_-->`;
  // clang-format on
}
