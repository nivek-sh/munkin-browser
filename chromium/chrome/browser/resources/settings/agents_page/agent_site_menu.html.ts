// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentSiteMenuElement} from './agent_site_menu.js';

export function getHtml(this: AgentSiteMenuElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<cr-action-menu id="menu" role-description="$i18n{menu}">
  ${this.getItems_().map(item => html`
    <button class="dropdown-item" role="menuitemradio"
        aria-checked="${item.isCurrent}" data-state="${item.state}"
        @click="${this.onItemClick_}">
      <cr-icon icon="cr:check"></cr-icon>
      <span>${item.text}</span>
    </button>
  `)}
</cr-action-menu>
<cr-toast id="toast" duration="10000">
  <div id="message">${this.message_}</div>
  ${this.canUndo_ ? html`
    <cr-button id="undo" @click="${this.onUndoClick_}">
      $i18n{agentsUndo}
    </cr-button>
  ` : ''}
</cr-toast>
<!--_html_template_end_-->`;
  // clang-format on
}
