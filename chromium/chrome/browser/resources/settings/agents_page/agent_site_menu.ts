// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_action_menu/cr_action_menu.js';
import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_icon/cr_icon.js';
import 'chrome://resources/cr_elements/cr_toast/cr_toast.js';
import 'chrome://resources/cr_elements/icons.html.js';

import type {CrActionMenuElement} from 'chrome://resources/cr_elements/cr_action_menu/cr_action_menu.js';
import type {CrToastElement} from 'chrome://resources/cr_elements/cr_toast/cr_toast.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_site_menu.css.js';
import {getHtml} from './agent_site_menu.html.js';
import type {SiteState, VisitedSite} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl} from './agents_browser_proxy.js';

export interface AgentSiteMenuElement {
  $: {
    menu: CrActionMenuElement,
    toast: CrToastElement,
  };
}

export interface SiteMenuItem {
  state: SiteState;
  text: string;
  isCurrent: boolean;
}

/**
 * @fileoverview The menu to let the agents go or not to one or several sites
 * where they have been, and what tells that it's done, with a way to take it
 * back. It fires 'site-state-changed' after each change.
 */
export class AgentSiteMenuElement extends CrLitElement {
  static get is() {
    return 'settings-agent-site-menu';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      sites_: {type: Array},
      message_: {type: String},
      canUndo_: {type: Boolean},
    };
  }

  protected accessor sites_: VisitedSite[] = [];
  protected accessor message_: string = '';
  protected accessor canUndo_: boolean = false;

  async showAt(anchor: HTMLElement, sites: VisitedSite[]) {
    this.sites_ = sites;
    await this.updateComplete;
    this.$.menu.showAt(anchor);
  }

  protected getItems_(): SiteMenuItem[] {
    const names = new Set(
        this.sites_.filter(site => site.canGo).map(site => site.profile));
    const items: SiteMenuItem[] = [];
    const add = (state: SiteState, text: string) => items.push({
      state,
      text,
      isCurrent: !!state && this.sites_.every(site => site.state === state),
    });
    if (names.size === 1) {
      const name = [...names][0];
      add('allowed', loadTimeData.getStringF('agentsHistoryAllow', name));
      add('blocked', loadTimeData.getStringF('agentsHistoryNever', name));
    } else if (names.size) {
      add('allowed', loadTimeData.getString('agentsHistoryAllowEach'));
      add('blocked', loadTimeData.getString('agentsHistoryNeverEach'));
    }
    add('everywhere', loadTimeData.getString('agentsHistoryEverywhere'));
    if (this.sites_.some(site => site.rules)) {
      add('',
          this.sites_.length === 1 ?
              loadTimeData.getStringF(
                  'agentsHistoryRemove', this.sites_[0].rules) :
              loadTimeData.getString('agentsHistoryRemoveAll'));
    }
    return items;
  }

  protected async onItemClick_(e: Event) {
    const state =
        (e.currentTarget as HTMLElement).dataset['state'] as SiteState;
    this.$.menu.close();
    const {message, canUndo} =
        await AgentsBrowserProxyImpl.getInstance().changeSites(
            this.sites_, state);
    this.tell_(message, canUndo);
    this.fire('site-state-changed');
  }

  protected async onUndoClick_() {
    const could = await AgentsBrowserProxyImpl.getInstance().undoSites();
    this.tell_(
        loadTimeData.getString(
            could ? 'agentsUndone' : 'agentsHistoryNotUndone'),
        false);
  }

  private tell_(message: string, canUndo: boolean) {
    this.message_ = message;
    this.canUndo_ = canUndo;
    this.$.toast.show();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-site-menu': AgentSiteMenuElement;
  }
}

customElements.define(AgentSiteMenuElement.is, AgentSiteMenuElement);
