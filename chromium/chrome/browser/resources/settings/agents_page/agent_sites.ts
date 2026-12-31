// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_checkbox/cr_checkbox.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import 'chrome://resources/cr_elements/cr_search_field/cr_search_field.js';
import 'chrome://resources/cr_elements/icons.html.js';
import './agent_site_menu.js';
import './agent_site_state.js';

import type {CrCheckboxElement} from 'chrome://resources/cr_elements/cr_checkbox/cr_checkbox.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import type {AgentSiteMenuElement} from './agent_site_menu.js';
import {getCss} from './agent_sites.css.js';
import {getHtml} from './agent_sites.html.js';
import type {VisitedSite} from './agents_browser_proxy.js';

// With no more sites than these, there's no need to choose several of them.
const FEW_SITES = 3;
// With more sites than these, it's worth searching in them.
const MANY_SITES = 8;

export interface AgentSitesElement {
  $: {
    menu: AgentSiteMenuElement,
  };
}

function getId(site: VisitedSite): string {
  return `${site.place}|${site.profile}`;
}

/**
 * @fileoverview Where the agents have been, and whether they can go back. It
 * fires 'see-site' with a VisitedSite to see what they did there.
 */
export class AgentSitesElement extends CrLitElement {
  static get is() {
    return 'settings-agent-sites';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      sites: {type: Array},
      colors: {type: Object},
      chosen_: {type: Object},
      search_: {type: String},
    };
  }

  accessor sites: VisitedSite[] = [];
  // Of the spaces, by their ids.
  accessor colors: Record<string, string> = {};
  // The ids of some of them.
  protected accessor chosen_: Set<string> = new Set();
  protected accessor search_: string = '';

  protected canChoose_(): boolean {
    return this.sites.length > FEW_SITES;
  }

  protected canSearch_(): boolean {
    return this.sites.length > MANY_SITES;
  }

  protected getShown_(): VisitedSite[] {
    const text = this.search_.trim().toLowerCase();
    return this.sites.filter(
        site => site.label.includes(text) || site.host.includes(text));
  }

  // They may have gone since they were chosen.
  protected getChosen_(): VisitedSite[] {
    return this.sites.filter(site => this.isChosen_(site));
  }

  protected isChosen_(site: VisitedSite): boolean {
    return this.chosen_.has(getId(site));
  }

  protected areAllChosen_(): boolean {
    const shown = this.getShown_();
    return !!shown.length && shown.every(site => this.isChosen_(site));
  }

  protected getChosenText_(): string {
    const count = this.getChosen_().length;
    return count ?
        loadTimeData.getStringF('agentsHistoryChosen', count) :
        loadTimeData.getString('agentsHistoryChooseAll');
  }

  protected getNotFoundText_(): string {
    return loadTimeData.getStringF('agentsHistoryNotFound', this.search_);
  }

  protected getSiteText_(message: string, site: VisitedSite): string {
    return loadTimeData.getStringF(message, site.label);
  }

  protected getColor_(site: VisitedSite): string {
    return `--space-color: ${this.colors[site.space] || 'currentColor'}`;
  }

  private getSiteOf_(e: Event): VisitedSite {
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    return this.getShown_()[index];
  }

  protected onAllChange_(e: Event) {
    const isChosen = (e.target as CrCheckboxElement).checked;
    this.choose_(this.getShown_(), isChosen);
  }

  protected onSiteChange_(e: Event) {
    const isChosen = (e.target as CrCheckboxElement).checked;
    this.choose_([this.getSiteOf_(e)], isChosen);
  }

  private choose_(sites: VisitedSite[], isChosen: boolean) {
    const chosen = new Set(this.chosen_);
    for (const site of sites) {
      if (isChosen) {
        chosen.add(getId(site));
      } else {
        chosen.delete(getId(site));
      }
    }
    this.chosen_ = chosen;
  }

  protected onSearchChanged_(e: CustomEvent<string>) {
    this.search_ = e.detail;
  }

  protected onChosenClick_(e: Event) {
    this.$.menu.showAt(e.currentTarget as HTMLElement, this.getChosen_());
  }

  protected onMenuClick_(e: Event) {
    this.$.menu.showAt(e.currentTarget as HTMLElement, [this.getSiteOf_(e)]);
  }

  protected onSiteStateChanged_() {
    this.chosen_ = new Set();
  }

  protected onSeeClick_(e: Event) {
    this.fire('see-site', this.getSiteOf_(e));
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-sites': AgentSitesElement;
  }
}

customElements.define(AgentSitesElement.is, AgentSitesElement);
