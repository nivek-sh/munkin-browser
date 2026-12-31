// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentSiteStateElement} from './agent_site_state.js';

export function getHtml(this: AgentSiteStateElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
${this.state ? html`
  <cr-icon icon="${this.getIcon_()}"></cr-icon>
  <span>${this.getText_()}</span>
` : ''}
<!--_html_template_end_-->`;
  // clang-format on
}
