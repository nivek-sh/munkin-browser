// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {modes} from './agent_templates.js';
import type {MunkinAiAppElement} from './app.js';
import {ICONS} from './icons.js';
import {addMenu, chips, choice, mentionMenu, messages} from './templates.js';

export function getHtml(this: MunkinAiAppElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${this.state_ ? html`
  <header>
    <button id="choice" aria-expanded="${this.menu_ === 'choice'}"
        aria-haspopup="dialog" title="${this.getOptionsHelp_()}"
        @click="${this.onChoiceClick_}">
      ${this.isAgentMode_() ? ICONS.agent : ''}
      <span class="name">${this.getHeader_()}
        <span class="hint">${this.getHeaderHint_()}</span></span>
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

<div id="body">
  <div id="messages" role="log" tabindex="-1"
      @scroll="${this.onMessagesScroll_}" @click="${this.onMessagesClick_}"
      @auxclick="${this.onMessagesAuxclick_}">
    <div id="list">${messages.call(this)}</div>
  </div>
  ${this.isQuestionHidden_() ? html`
    <button id="jump" @click="${this.onJumpClick_}">$i18n{taskJump}
      ${ICONS.down}</button>
  ` : ''}
  ${this.showsSteps_ ? html`
    <munkin-ai-agent-steps .task="${this.getLastTask_()}"
        @close="${this.onStepsClose_}"></munkin-ai-agent-steps>
  ` : ''}
</div>

<footer class="${this.isAgentMode_() ? 'agent' : ''}">
  ${addMenu.call(this)}
  ${mentionMenu.call(this)}
  ${chips.call(this)}
  <textarea id="question" rows="1" .value="${this.question_}"
      placeholder="${this.getPlaceholder_()}"
      aria-label="${this.getPlaceholder_()}" ?disabled="${!this.canWrite_()}"
      aria-controls="mentions" aria-activedescendant="${this.getActiveMention_()}"
      @input="${this.onQuestionInput_}" @keydown="${this.onQuestionKeydown_}">
  </textarea>
  <div class="tools">
    <button class="small" title="$i18n{add}" aria-label="$i18n{add}"
        aria-haspopup="menu" aria-expanded="${this.menu_ === 'add'}"
        @click="${this.onAddClick_}">${ICONS.add}</button>
    ${modes.call(this)}
    ${this.state_?.isBusy ? html`
      <button class="small primary" title="$i18n{stop}"
          aria-label="$i18n{stop}" @click="${this.onStopClick_}">
        ${ICONS.stop}</button>
    ` : ''}
    ${!this.state_?.isBusy && this.isAgentMode_() ? html`
      <button id="send" class="primary agent" title="${this.getSendHelp_()}"
          ?disabled="${!this.canSend_()}" @click="${this.onSendClick_}">
        <span class="name">$i18n{taskSend}</span>${ICONS.agent}</button>
    ` : ''}
    ${!this.state_?.isBusy && !this.isAgentMode_() ? html`
      <button id="send" class="small primary" title="$i18n{send}"
          aria-label="$i18n{send}" ?disabled="${!this.canSend_()}"
          @click="${this.onSendClick_}">${ICONS.send}</button>
    ` : ''}
  </div>
</footer>
<!--_html_template_end_-->`;
  // clang-format on
}
