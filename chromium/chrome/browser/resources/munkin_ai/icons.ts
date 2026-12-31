// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import type {TemplateResult} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

function icon(path: string): TemplateResult {
  return html`<svg class="icon" viewBox="0 0 20 20" aria-hidden="true">
    <path d="${path}"></path>
  </svg>`;
}

export const ICONS = {
  add: icon('M10 4v12M4 10h12'),
  agent: icon('M5 3.5l10.5 6-4.7 1.3-1.3 4.7z'),
  check: icon('m4.5 10.5 3.5 3.5 7.5-8'),
  close: icon('m5 5 10 10M15 5 5 15'),
  copy: icon('M7.5 7.5h8.5v8.5H7.5zM12.5 7V4H4v8.5h3'),
  down: icon('m6 8 4 4 4-4'),
  list: icon('M7.5 5.5H16M7.5 10H16M7.5 14.5H16M4 5.5h.01M4 10h.01M4 14.5h.01'),
  more: icon('M5 10h.01M10 10h.01M15 10h.01'),
  page: icon('M5 3h7l3.5 3.5V17H5zM12 3v3.5h3.5'),
  pause: icon('M7.5 6v8M12.5 6v8'),
  play: icon('M7.5 5.5v9l7-4.5z'),
  right: icon('m8 6 4 4-4 4'),
  send: icon('M10 16V4.5M5 9.5l5-5 5 5'),
  stop: icon('M6.5 6.5h7v7h-7z'),
  text: icon('M4 5.5h12M4 10h12M4 14.5h7'),
  trash: icon('M4 6h12M8 6V4h4v2M5.5 6l.8 10.5h7.400L14.5 6'),
  warning: icon('M10 3.5 17 16H3zM10 8.5v3.5M10 14h.01'),
};
