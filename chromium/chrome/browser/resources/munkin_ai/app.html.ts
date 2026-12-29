// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {MunkinAiAppElement} from './app.js';
import {ICONS} from './icons.js';
import {addMenu, answer, chips, choice, empty, mentionMenu, question} from './templates.js';

export function getHtml(this: MunkinAiAppElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${this.state_ ? html`
  <header>
    <button id="choice" aria-expanded="${this.menu_ === 'choice'}"
        aria-haspopup="dialog" title="$i18n{options}"
        @click="${this.onChoiceClick_}">
      <span class="name">${this.getProgramName_()}
        <span class="hint">${this.getModelText_()}</span></span>
      ${ICONS.down}
    </button>
    <button class="small" title="$i18n{clear}" aria-label="$i18n{clear}"
        ?hidden="${!this.state_.messages.length}"
        @click="${this.onClearClick_}">${ICONS.trash}</button>
    <button class="small" title="$i18n{close}" aria-label="$i18n{close}"
        @click="${this.onCloseClick_}">${ICONS.close}</button>
    ${choice.call(this)}
  </header>
` : ''}

<div id="messages" role="log" tabindex="-1" @scroll="${this.onMessagesScroll_}"
    @click="${this.onMessagesClick_}" @auxclick="${this.onMessagesAuxclick_}">
  ${empty.call(this)}
  ${this.state_?.messages.map((message, i) => html`${message.isAnswer ?
      answer.call(this, message, i) : question.call(this, message)}`)}
</div>

<footer>
  ${addMenu.call(this)}
  ${mentionMenu.call(this)}
  ${chips.call(this)}
  <textarea id="question" rows="1" .value="${this.question_}"
      placeholder="$i18n{placeholder}" aria-label="$i18n{placeholder}"
      aria-controls="mentions" aria-activedescendant="${this.getActiveMention_()}"
      @input="${this.onQuestionInput_}" @keydown="${this.onQuestionKeydown_}">
  </textarea>
  <div class="tools">
    <button class="small" title="$i18n{add}" aria-label="$i18n{add}"
        aria-haspopup="menu" aria-expanded="${this.menu_ === 'add'}"
        @click="${this.onAddClick_}">${ICONS.add}</button>
    ${this.state_?.isBusy ? html`
      <button class="small primary" title="$i18n{stop}"
          aria-label="$i18n{stop}" @click="${this.onStopClick_}">
        ${ICONS.stop}</button>
    ` : html`
      <button class="small primary" title="$i18n{send}"
          aria-label="$i18n{send}" ?disabled="${!this.canSend_()}"
          @click="${this.onSendClick_}">${ICONS.send}</button>
    `}
  </div>
</footer>
<!--_html_template_end_-->`;
  // clang-format on
}
