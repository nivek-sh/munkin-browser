// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentNewProfileDialogElement} from './agent_new_profile_dialog.js';

export function getHtml(this: AgentNewProfileDialogElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<cr-dialog id="dialog" show-on-attach>
  <div slot="title">$i18n{agentsNewProfile}</div>
  <div slot="body">
    <cr-input id="name" label="$i18n{agentsName}" autofocus
        placeholder="$i18n{agentsNameExample}" maxlength="40"
        .value="${this.name_}" @value-changed="${this.onNameValueChanged_}"
        ?invalid="${!!this.error_}" error-message="${this.error_}">
    </cr-input>
    <div id="startFrom">$i18n{agentsStartFrom}</div>
    <cr-radio-group aria-labelledby="startFrom" .selected="${this.template_}"
        @selected-changed="${this.onTemplateSelectedChanged_}">
      ${this.templates_.map(template => html`
        <cr-radio-button name="${template.id}" label="${template.name}">
          <div class="cr-secondary-text">${template.description}</div>
        </cr-radio-button>
      `)}
    </cr-radio-group>
    <p class="cr-secondary-text">$i18n{agentsNewProfileNote}</p>
  </div>
  <div slot="button-container">
    <cr-button class="cancel-button" @click="${this.onCancelClick_}">
      $i18n{cancel}
    </cr-button>
    <cr-button id="create" class="action-button"
        @click="${this.onCreateClick_}">
      $i18n{agentsCreate}
    </cr-button>
  </div>
</cr-dialog>
<!--_html_template_end_-->`;
  // clang-format on
}
