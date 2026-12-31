// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_components/cr_shortcut_input/cr_shortcut_input.js';
import '../settings_page/settings_section.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_work.css.js';
import {getHtml} from './agent_work.html.js';
import type {AgentsState, LastWindow} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl, MOST_AGENTS} from './agents_browser_proxy.js';

/** @fileoverview How many agents there can be, and how they stop. */
export class AgentWorkElement extends CrLitElement {
  static get is() {
    return 'settings-agent-work';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      state: {type: Object},
      shortcut_: {type: String},
      error_: {type: String},
    };
  }

  accessor state: AgentsState|null = null;
  protected accessor shortcut_: string = '';
  // Why the last shortcut can't be.
  protected accessor error_: string = '';

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);

    if (changedProperties.has('state')) {
      this.shortcut_ = this.state!.stopShortcut;
    }
  }

  override async firstUpdated(changedProperties: PropertyValues<this>) {
    super.firstUpdated(changedProperties);

    // The field has a width of its own, where "Ctrl + Shift + Home" doesn't
    // fit.
    const field = this.shadowRoot.querySelector('cr-shortcut-input')!;
    await field.updateComplete;
    const main = field.shadowRoot.querySelector<HTMLElement>('#main');
    if (main) {
      main.style.width = '100%';
    }
  }

  protected getNumbers_(): number[] {
    return Array.from({length: MOST_AGENTS}, (_, i) => i + 1);
  }

  protected onMaxAgentsChange_(e: Event) {
    AgentsBrowserProxyImpl.getInstance().setMaxAgents(
        Number((e.target as HTMLSelectElement).value));
  }

  protected onLastWindowChange_(e: Event) {
    AgentsBrowserProxyImpl.getInstance().setLastWindow(
        (e.target as HTMLSelectElement).value as LastWindow);
  }

  protected onInputCaptureChange_(e: CustomEvent<boolean>) {
    AgentsBrowserProxyImpl.getInstance().setIsTypingShortcut(e.detail);
  }

  protected async onShortcutUpdated_(e: CustomEvent<string>) {
    // The field already shows it.
    this.shortcut_ = e.detail;
    const error =
        await AgentsBrowserProxyImpl.getInstance().setStopShortcut(e.detail);
    this.error_ = error ?
        loadTimeData.getString(
            error === 'taken' ? 'agentsStopShortcutTaken' :
                                'agentsStopShortcutSimple') :
        '';
    if (error) {
      this.shortcut_ = this.state!.stopShortcut;
    }
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-work': AgentWorkElement;
  }
}

customElements.define(AgentWorkElement.is, AgentWorkElement);
