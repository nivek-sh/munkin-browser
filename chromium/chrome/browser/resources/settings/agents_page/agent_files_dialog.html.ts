// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentFilesDialogElement} from './agent_files_dialog.js';

export function getHtml(this: AgentFilesDialogElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<cr-dialog id="dialog" show-on-attach>
  <div slot="title">$i18n{agentsFilesTitle}</div>
  <div slot="body">
    ${this.files.length ? html`
      <ul>
        ${this.files.map(file => html`
          <li>
            <span title="${file}">${file}</span>
            <cr-icon-button iron-icon="cr:close" data-file="${file}"
                title="${this.getRemoveLabel_(file)}"
                @click="${this.onRemoveClick_}">
            </cr-icon-button>
          </li>
        `)}
      </ul>
    ` : html`<div id="empty">$i18n{agentsFilesEmpty}</div>`}
    <div id="buttons">
      <cr-button id="addFolder" @click="${this.onAddFolderClick_}">
        $i18n{agentsAddFolder}
      </cr-button>
      <cr-button id="addFile" @click="${this.onAddFileClick_}">
        $i18n{agentsAddFile}
      </cr-button>
    </div>
    <div id="message" role="status" ?hidden="${!this.message_}">
      ${this.message_}
    </div>
    <p class="cr-secondary-text">$i18n{agentsFilesWhere}</p>
    <p class="cr-secondary-text">$i18n{agentsFilesRisk}</p>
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
