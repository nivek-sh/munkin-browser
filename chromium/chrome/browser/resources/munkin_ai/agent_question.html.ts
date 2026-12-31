// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {MunkinAiAgentQuestionElement} from './agent_question.js';
import {ICONS} from './icons.js';

export function getHtml(this: MunkinAiAgentQuestionElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${this.question && this.isShown_() ? html`
  <div class="card" role="group" aria-label="${this.getLabel_()}">
    <div class="sentence">
      <span class="mark asks" aria-hidden="true">?</span>
      <div>${this.question.sentence.map(({text, isStrong}) => html`${isStrong ?
          html`<strong>${text}</strong>` : html`${text}`}`)}</div>
    </div>
    ${this.question.quote ? html`<p>${this.question.quote}</p>` : ''}
    ${this.question.warnings.map(warning => html`
      <p class="warning">${ICONS.warning}<span>${warning}</span></p>
    `)}
    ${this.question.file ? html`
      <div class="file">
        ${ICONS.page}
        <div>
          <strong>${this.question.file}</strong>
          <div class="hint">${this.question.fileDetails}</div>
        </div>
      </div>
    ` : ''}
    ${this.question.reason ? html`
      <p class="hint">${this.question.reason}</p>
    ` : ''}
    <div class="buttons">
      ${this.question.buttons.map((button, i) => html`
        <button data-index="${i}" class="${button.isMain ? 'primary' : ''}"
            ?disabled="${!this.canAnswer_}" @click="${this.onButtonClick_}">
          ${button.text}</button>
      `)}
      ${this.hasMenu_() ? html`
        <button id="more" class="small" popovertarget="menu"
            aria-haspopup="menu" title="$i18n{taskMore}"
            aria-label="$i18n{taskMore}" ?disabled="${!this.canAnswer_}">
          ${ICONS.more}</button>
        <div id="menu" class="menu" popover role="menu"
            aria-label="$i18n{taskMore}">
          ${this.question.lasting.map((button, i) => html`
            <button class="item" role="menuitem" data-index="${i}"
                data-lasting="true" @click="${this.onButtonClick_}">
              ${button.text}</button>
          `)}
          ${this.question.hasPage ? html`
            <button class="item" role="menuitem" popovertarget="menu"
                @click="${this.onSeeClick_}">$i18n{taskSeePage}</button>
          ` : ''}
        </div>
      ` : ''}
      ${this.question.hasPage && !this.hasMenu_() ? html`
        <button id="see" @click="${this.onSeeClick_}">$i18n{taskSeePage}
        </button>
      ` : ''}
    </div>
  </div>
` : ''}
<!--_html_template_end_-->`;
  // clang-format on
}
