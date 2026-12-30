// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getCss} from './agent_choice.css.js';
import {getHtml} from './agent_choice.html.js';

export interface AgentChoiceOption {
  value: string;
  label: string;
  // For screen readers, if the label isn't enough.
  description?: string;
}

/**
 * @fileoverview A few options next to each other, with one of them chosen. It
 * fires 'choice-changed' with the value of the one that the person chooses.
 */
export class AgentChoiceElement extends CrLitElement {
  static get is() {
    return 'settings-agent-choice';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      label: {type: String},
      options: {type: Array},
      value: {type: String},
    };
  }

  accessor label: string = '';
  accessor options: AgentChoiceOption[] = [];
  accessor value: string = '';

  protected onChange_(e: Event) {
    this.fire('choice-changed', (e.target as HTMLInputElement).value);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-choice': AgentChoiceElement;
  }
}

customElements.define(AgentChoiceElement.is, AgentChoiceElement);
