// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentChoiceElement} from './agent_choice.js';

export function getHtml(this: AgentChoiceElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<div role="radiogroup" aria-label="${this.label}">
  ${this.options.map(option => html`
    <label>
      <input type="radio" name="choice" value="${option.value}"
          aria-label="${option.description || option.label}"
          .checked="${option.value === this.value}"
          @change="${this.onChange_}">
      <span>${option.label}</span>
    </label>
  `)}
</div>
<!--_html_template_end_-->`;
  // clang-format on
}
