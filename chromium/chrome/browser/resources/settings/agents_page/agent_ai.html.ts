// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentAiElement} from './agent_ai.js';

export function getHtml(this: AgentAiElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<label>
  $i18n{agentsProvider}
  <select id="program" class="md-select" @change="${this.onProgramChange_}">
    ${this.installed.map(program => html`
      <option .value="${program.id}"
          .selected="${program.id === this.choice.program}">
        ${program.name}
      </option>
    `)}
  </select>
</label>
<label>
  $i18n{agentsModel}
  <select id="model" class="md-select" ?disabled="${!this.models_}"
      @change="${this.onModelChange_}">
    ${this.getModels_().map(model => html`
      <option .value="${model.id}"
          .selected="${model.id === this.choice.model}">
        ${model.name}
      </option>
    `)}
  </select>
</label>
<label ?hidden="${!!this.models_ && !this.hasEfforts_()}">
  $i18n{agentsEffort}
  <select id="effort" class="md-select" ?disabled="${!this.hasEfforts_()}"
      @change="${this.onEffortChange_}">
    ${this.getEfforts_().map(effort => html`
      <option .value="${effort.id}"
          .selected="${effort.id === this.getEffort_()}">
        ${effort.name}
      </option>
    `)}
  </select>
</label>
<!--_html_template_end_-->`;
  // clang-format on
}
