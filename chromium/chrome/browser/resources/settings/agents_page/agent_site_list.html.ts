// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentSiteListElement} from './agent_site_list.js';

export function getHtml(this: AgentSiteListElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<div id="add">
  <cr-input id="input" aria-label="${this.label}"
      placeholder="${this.getPlaceholder_()}" .value="${this.text_}"
      @value-changed="${this.onTextValueChanged_}" @keydown="${this.onKeydown_}"
      spellcheck="false">
  </cr-input>
  <cr-button id="addButton" @click="${this.onAddClick_}">
    $i18n{agentsAdd}
  </cr-button>
</div>
<div id="message" role="status" ?error="${this.isError_}">
  ${this.message_}
  ${this.removedFrom_ ? html`
    <button id="undo" @click="${this.onUndoClick_}">$i18n{agentsUndo}</button>
  ` : ''}
</div>
<ul id="sites" aria-label="${this.label}"
    style="min-height: ${this.height_}px">
  ${this.sites.map(site => html`
    <li ?hidden="${this.isHidden_(site)}">
      <span>${this.getLabel_(site)}</span>
      <cr-icon-button iron-icon="cr:close" data-site="${site}"
          title="${this.getRemoveLabel_(site)}"
          @click="${this.onRemoveClick_}">
      </cr-icon-button>
    </li>
  `)}
</ul>
<!--_html_template_end_-->`;
  // clang-format on
}
