// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';
import 'chrome://resources/cr_elements/icons.html.js';

import type {CrInputElement} from 'chrome://resources/cr_elements/cr_input/cr_input.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_site_list.css.js';
import {getHtml} from './agent_site_list.html.js';
import type {ParsedSite} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl} from './agents_browser_proxy.js';

// With more sites than these, it's worth saying that they can be searched.
const FEW_SITES = 8;

export interface SitesChange {
  sites: string[];
  // Without the ones that are now in this list.
  otherSites: string[];
}

export interface AgentSiteListElement {
  $: {
    input: CrInputElement,
    sites: HTMLElement,
  };
}

/**
 * @fileoverview A list of sites with a field to add them, which also searches
 * in it. It fires 'sites-changed' with a SitesChange.
 */
export class AgentSiteListElement extends CrLitElement {
  static get is() {
    return 'settings-agent-site-list';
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
      sites: {type: Array},
      otherSites: {type: Array},
      isAllowed: {type: Boolean},
      labels: {type: Object},
      text_: {type: String},
      message_: {type: String},
      isError_: {type: Boolean},
      removedFrom_: {type: Array},
      height_: {type: Number},
    };
  }

  accessor label: string = '';
  accessor sites: string[] = [];
  // The ones of the opposite list, since a site is only in one.
  accessor otherSites: string[] = [];
  accessor isAllowed: boolean = false;
  accessor labels: Record<string, string> = {};
  protected accessor text_: string = '';
  protected accessor message_: string = '';
  protected accessor isError_: boolean = false;
  // The sites that there were before the last one was removed.
  protected accessor removedFrom_: string[]|null = null;
  // What the list measures while it's searched, so that nothing moves.
  protected accessor height_: number = 0;

  override focus() {
    this.$.input.focus();
  }

  protected getLabel_(site: string): string {
    return this.labels[site] || site;
  }

  protected getPlaceholder_(): string {
    return loadTimeData.getString(
        this.sites.length > FEW_SITES ? 'agentsAddOrSearchExample' :
                                        'agentsAddSiteExample');
  }

  protected getRemoveLabel_(site: string): string {
    return loadTimeData.getStringF('agentsRemoveSite', this.getLabel_(site));
  }

  protected isHidden_(site: string): boolean {
    const text = this.text_.trim().toLowerCase().replace(/^=/, '');
    // Several ones are to be added, not to search them.
    return !!text && !/[\s,;]/.test(text) && !site.includes(text) &&
        !this.getLabel_(site).includes(text);
  }

  protected onTextValueChanged_(e: CustomEvent<{value: string}>) {
    if (!this.text_ && e.detail.value) {
      this.height_ = this.$.sites.offsetHeight;
    } else if (!e.detail.value) {
      this.height_ = 0;
    }
    this.text_ = e.detail.value;
  }

  protected onKeydown_(e: KeyboardEvent) {
    if (e.key === 'Enter' && !e.isComposing) {
      // The dialog would close.
      e.preventDefault();
      e.stopPropagation();
      this.add_();
    }
  }

  protected onAddClick_() {
    this.add_();
  }

  private async add_() {
    const texts = this.text_.split(/[\s,;]+/).filter(text => text);
    if (!texts.length) {
      this.$.input.focus();
      return;
    }
    const results = await AgentsBrowserProxyImpl.getInstance().parseSites(
        texts, this.isAllowed);

    const added: string[] = [];
    const rejected: string[] = [];
    let error = '';
    let moved = '';
    results.forEach((result, i) => {
      const message = this.getError_(result, texts[i], added);
      if (message) {
        error = error || message;
        rejected.push(texts[i]);
        return;
      }
      added.unshift(result.site!);
      if (this.otherSites.includes(result.site!)) {
        moved = result.label!;
      }
    });

    // What couldn't be added stays, to correct it.
    this.text_ = rejected.join(' ');
    this.height_ = 0;
    this.isError_ = !!error;
    this.removedFrom_ = null;
    this.message_ = error ||
        (moved ? loadTimeData.getStringF('agentsSiteMoved', moved) :
                 loadTimeData.getString('agentsSiteAdded'));
    if (added.length) {
      this.fireChange_(
          [...added, ...this.sites],
          this.otherSites.filter(site => !added.includes(site)));
    }
    this.$.input.focus();
  }

  private getError_(result: ParsedSite, text: string, added: string[]):
      string {
    switch (result.error) {
      case 'invalid':
        return loadTimeData.getString('agentsSiteInvalid');
      case 'path':
        return loadTimeData.getString('agentsSiteWithPath');
      case 'wide':
        return loadTimeData.getStringF('agentsSiteTooWide', text);
      default:
        break;
    }
    if (this.sites.includes(result.site!) || added.includes(result.site!)) {
      return loadTimeData.getStringF('agentsSiteRepeated', result.label!);
    }
    // The blocked ones win, so it isn't taken from there without noticing.
    return this.isAllowed && this.otherSites.includes(result.site!) ?
        loadTimeData.getStringF('agentsSiteBlocked', result.label!) :
        '';
  }

  protected onRemoveClick_(e: Event) {
    const removed = (e.currentTarget as HTMLElement).dataset['site']!;
    this.message_ =
        loadTimeData.getStringF('agentsSiteRemoved', this.getLabel_(removed));
    this.isError_ = false;
    this.removedFrom_ = this.sites;
    this.fireChange_(
        this.sites.filter(site => site !== removed), this.otherSites);
    // Its button isn't there anymore.
    this.$.input.focus();
  }

  protected onUndoClick_() {
    this.fireChange_(this.removedFrom_!, this.otherSites);
    this.removedFrom_ = null;
    this.message_ = loadTimeData.getString('agentsUndone');
    this.$.input.focus();
  }

  private fireChange_(sites: string[], otherSites: string[]) {
    this.fire('sites-changed', {sites, otherSites});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-site-list': AgentSiteListElement;
  }
}

customElements.define(AgentSiteListElement.is, AgentSiteListElement);
