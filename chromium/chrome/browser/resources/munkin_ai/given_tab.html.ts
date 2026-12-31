// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html, nothing} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {MunkinGivenTabElement} from './given_tab.js';
import {ICONS} from './icons.js';

export function getHtml(this: MunkinGivenTabElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${ICONS.agent}
<h1>${this.state_!.heading}</h1>
<p>${this.getNow_()}${this.ago_ ? html`
  <span class="time">· ${this.ago_}</span>` : nothing}</p>
<div class="buttons">
  ${this.state_!.asks ? html`
    <button id="answer" class="primary" @click="${this.onAnswerClick_}">
      $i18n{answer}</button>
  ` : html`
    <button id="see" class="primary" @click="${this.onSeeClick_}">
      $i18n{see}</button>
  `}
  <button id="take-back" @click="${this.onTakeBackClick_}">
    $i18n{takeBack}</button>
</div>
<!--_html_template_end_-->`;
  // clang-format on
}
