// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_icon/cr_icon.js';
import 'chrome://resources/cr_elements/icons.html.js';
import '../icons.html.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_site_state.css.js';
import {getHtml} from './agent_site_state.html.js';
import type {SiteState} from './agents_browser_proxy.js';

const TEXTS: Record<SiteState, string> = {
  '': '',
  'allowed': 'agentsHistoryStateAllowed',
  'blocked': 'agentsHistoryStateBlocked',
  'everywhere': 'agentsHistoryStateEverywhere',
};

/** @fileoverview What agents can do in a site, if it's in a list. */
export class AgentSiteStateElement extends CrLitElement {
  static get is() {
    return 'settings-agent-site-state';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      state: {
        type: String,
        reflect: true,
      },
    };
  }

  accessor state: SiteState = '';

  protected getIcon_(): string {
    return this.state === 'allowed' ? 'cr:check' : 'settings:block';
  }

  protected getText_(): string {
    return loadTimeData.getString(TEXTS[this.state]);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-site-state': AgentSiteStateElement;
  }
}

customElements.define(AgentSiteStateElement.is, AgentSiteStateElement);
