// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {getFaviconForPageURL} from 'chrome://resources/js/icon.js';
import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {MunkinAiAgentCardElement} from './agent_card.js';
import {ICONS} from './icons.js';

export function getHtml(this: MunkinAiAgentCardElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<div class="card" role="group" aria-label="${this.getLabel_()}">
  <div class="row">
    <span class="dot" ?data-off="${!this.isWorking_()}"></span>
    <strong role="status">${this.getState_()}</strong>
    ${this.time_ && this.live?.state !== 'asks' ? html`
      <span class="hint name">· ${this.time_}</span>
    ` : ''}
    <button id="see" title="$i18n{taskSeeHelp}"
        ?disabled="${!this.live?.canSee}" @click="${this.onSeeClick_}">$i18n{taskSee}</button>
    ${this.live?.isPaused ? html`
      <button id="pause" class="small" title="$i18n{taskResume}"
          aria-label="$i18n{taskResume}" @click="${this.onPauseClick_}">
        ${ICONS.play}</button>
    ` : html`
      <button id="pause" class="small" title="$i18n{taskPause}"
          aria-label="$i18n{taskPause}" ?disabled="${!this.live?.canSee}"
          @click="${this.onPauseClick_}">${ICONS.pause}</button>
    `}
    <button id="stop" class="small" title="$i18n{taskStop}"
        aria-label="$i18n{taskStop}" @click="${this.onStopClick_}">
      ${ICONS.stop}</button>
  </div>
  ${this.live?.step ? html`
    <div class="line">
      ${this.live.site ? html`
        <span class="favicon"
            style="background-image: ${
                getFaviconForPageURL(this.live.url!, false)}">
        </span>
        <span class="name">${this.live.site}</span>
      ` : ''}
    </div>
    <div class="line" title="${this.live.step}">
      <span class="name">${this.live.step}</span>
    </div>
  ` : ''}
  <button id="steps" aria-haspopup="dialog" ?hidden="${!this.live?.step}"
      ?disabled="${!this.task?.summary}"
      @click="${this.onStepsClick_}">
    <span class="name">${this.task?.summary ?? ''}</span>
    <span class="go">$i18n{taskSteps}${ICONS.right}</span>
  </button>
</div>
<!--_html_template_end_-->`;
  // clang-format on
}
