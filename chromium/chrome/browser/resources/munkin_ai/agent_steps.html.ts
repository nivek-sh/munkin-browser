// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {getFaviconForPageURL} from 'chrome://resources/js/icon.js';
import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {MunkinAiAgentStepsElement} from './agent_steps.js';
import {ICONS} from './icons.js';

export function getHtml(this: MunkinAiAgentStepsElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<div id="sheet" role="dialog" aria-label="$i18n{taskSteps}"
    @keydown="${this.onKeydown_}">
  <div id="head">
    <h2>$i18n{taskSteps}</h2>
    <button id="close" class="small" title="$i18n{close}"
        aria-label="$i18n{close}" @click="${this.onCloseClick_}">
      ${ICONS.close}</button>
  </div>
  <div class="segments" role="group" aria-label="$i18n{taskWhichSteps}">
    <button id="all" aria-pressed="${!this.isNotableOnly_}"
        @click="${this.onAllClick_}">${this.getAllText_()}</button>
    <button id="notable" aria-pressed="${this.isNotableOnly_}"
        @click="${this.onNotableClick_}">${this.getNotableText_()}</button>
  </div>
  <div id="list" tabindex="0" aria-label="$i18n{taskSteps}"
      @scroll="${this.onListScroll_}">
    ${this.getGroups_().map(group => html`
      <h3>
        ${group.site ? html`
          <span class="favicon" style="background-image: ${
              getFaviconForPageURL(group.url, false)}"></span>
          <span class="name">${group.site}</span>
        ` : html`<span class="name">$i18n{taskNoSite}</span>`}
        <span class="hint">${group.count}</span>
      </h3>
      <ol>
        ${group.steps.map(step => html`
          <li>
            ${step.kind === 'question' ? html`
              <span class="mark asks" role="img"
                  aria-label="$i18n{taskMarkQuestion}">?</span>
            ` : ''}
            ${step.kind === 'allowed' ? html`
              <span class="mark asks" role="img"
                  aria-label="$i18n{taskMarkAllowed}">✓</span>
            ` : ''}
            ${step.kind === 'failure' ? html`
              <span class="mark failure" role="img"
                  aria-label="$i18n{taskMarkFailure}">!</span>
            ` : ''}
            ${step.kind === 'file' ? html`
              <span class="mark" role="img"
                  aria-label="$i18n{taskMarkFile}">↑</span>
            ` : ''}
            ${step.text}
            ${step.result ? html`
              <span class="hint">· ${step.result}</span>
            ` : ''}
            ${step.error ? html`
              <span class="hint">· ${step.error}</span>
            ` : ''}
          </li>
        `)}
      </ol>
    `)}
    ${this.groups_.length && !this.getGroups_().length ? html`
      <p class="hint">$i18n{taskNothingNotable}</p>
    ` : ''}
  </div>
  ${this.task?.run ? html`
    <button id="run" class="plain" @click="${this.onRunClick_}">
      $i18n{taskOpenRun}</button>
  ` : ''}
</div>
<!--_html_template_end_-->`;
  // clang-format on
}
