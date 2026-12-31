// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_link_row/cr_link_row.js';
import '../settings_page/settings_section.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';
import {routes} from '../route.js';
import {Router} from '../router.js';
import {SettingsViewMixinLit} from '../settings_page/settings_view_mixin_lit.js';

import {getCss} from './agent_history_card.css.js';
import {getHtml} from './agent_history_card.html.js';
import type {AgentsState} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl} from './agents_browser_proxy.js';

const AgentHistoryCardElementBase = SettingsViewMixinLit(CrLitElement);

/** @fileoverview The way to the history of the agents. */
export class AgentHistoryCardElement extends AgentHistoryCardElementBase {
  static get is() {
    return 'settings-agent-history-card';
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
    };
  }

  accessor state: AgentsState|null = null;

  protected getOptions_(): Array<{days: number, name: string}> {
    return [
      {days: 0, name: loadTimeData.getString('agentsHistoryKeepNone')},
      {days: 7, name: loadTimeData.getString('agentsHistoryKeepWeek')},
      {days: 30, name: loadTimeData.getString('agentsHistoryKeepMonth')},
      {days: 90, name: loadTimeData.getString('agentsHistoryKeepLong')},
    ];
  }

  protected onSeeClick_() {
    Router.getInstance().navigateTo(routes.AGENTS_HISTORY);
  }

  protected onDaysChange_(e: Event) {
    AgentsBrowserProxyImpl.getInstance().setDaysToKeep(
        Number((e.target as HTMLSelectElement).value));
  }

  override getFocusConfig() {
    return new Map([[routes.AGENTS_HISTORY.path, '#see']]);
  }

  override getAssociatedControlFor(_childViewId: string): HTMLElement {
    return this.shadowRoot.querySelector('cr-link-row')!;
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-history-card': AgentHistoryCardElement;
  }
}

customElements.define(AgentHistoryCardElement.is, AgentHistoryCardElement);
