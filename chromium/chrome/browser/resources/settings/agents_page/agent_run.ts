// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import 'chrome://resources/cr_elements/cr_tabs/cr_tabs.js';
import 'chrome://resources/cr_elements/icons.html.js';
import '../settings_page/settings_subpage.js';
import './agent_site_menu.js';
import './agent_site_state.js';
import './agent_sites.js';

import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';
import {routes} from '../route.js';
import type {Route} from '../router.js';
import {Router} from '../router.js';
import {SettingsViewMixinLit} from '../settings_page/settings_view_mixin_lit.js';

import {getCss} from './agent_run.css.js';
import {getHtml} from './agent_run.html.js';
import type {AgentSiteMenuElement} from './agent_site_menu.js';
import type {AgentRunDetails, AgentsState, AgentStep, VisitedSite} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl, getSpaceColors} from './agents_browser_proxy.js';

// How many are shown at first, and each time that the person wants more.
const MANY_STEPS = 100;

export enum RunTab {
  STEPS = 0,
  SITES = 1,
}

export interface AgentRunElement {
  $: {
    menu: AgentSiteMenuElement,
  };
}

// The steps that go one after the other in the same site, or without one.
export interface StepGroup {
  site: VisitedSite|undefined;
  steps: AgentStep[];
}

const AgentRunElementBase =
    SettingsViewMixinLit(WebUiListenerMixinLit(CrLitElement));

/** @fileoverview What an agent did in a run, and where it was. */
export class AgentRunElement extends AgentRunElementBase {
  static get is() {
    return 'settings-agent-run';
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
      run_: {type: Object},
      isLoaded_: {type: Boolean},
      tab_: {type: Number},
      isNotableOnly_: {type: Boolean},
      site_: {type: Object},
      maxSteps_: {type: Number},
    };
  }

  accessor state: AgentsState|null = null;
  // It's null if it isn't in the history anymore.
  protected accessor run_: AgentRunDetails|null = null;
  protected accessor isLoaded_: boolean = false;
  protected accessor tab_: RunTab = RunTab.STEPS;
  protected accessor isNotableOnly_: boolean = false;
  // The one to show, or null for all of them.
  protected accessor site_: VisitedSite|null = null;
  protected accessor maxSteps_: number = MANY_STEPS;
  private id_: string = '';
  private isLoading_: boolean = false;
  // Whether there's more than what is shown.
  private isOld_: boolean = false;

  override connectedCallback() {
    super.connectedCallback();

    const loadIfShown = () => {
      if (Router.getInstance().getCurrentRoute() === routes.AGENTS_RUN) {
        this.load_();
      }
    };
    this.addWebUiListener('agents-worked', loadIfShown);
    // The sites may be in other lists now.
    this.addWebUiListener('agents-changed', loadIfShown);
  }

  override currentRouteChanged(newRoute: Route, oldRoute?: Route) {
    super.currentRouteChanged(newRoute, oldRoute);

    if (newRoute === routes.AGENTS_RUN) {
      const id = Router.getInstance().getQueryParameters().get('id') || '';
      if (id !== this.id_ || oldRoute !== newRoute) {
        this.id_ = id;
        this.run_ = null;
        this.isLoaded_ = false;
        this.tab_ = RunTab.STEPS;
        this.isNotableOnly_ = false;
        this.site_ = null;
        this.maxSteps_ = MANY_STEPS;
      }
      this.load_();
    }
  }

  override focusBackButton() {
    this.shadowRoot.querySelector('settings-subpage')!.focusBackButton();
  }

  private async load_() {
    this.isOld_ = true;
    if (this.isLoading_) {
      return;
    }
    this.isLoading_ = true;
    while (this.isOld_) {
      this.isOld_ = false;
      this.run_ = await AgentsBrowserProxyImpl.getInstance().getRun(this.id_);
    }
    this.isLoading_ = false;
    this.isLoaded_ = true;
  }

  protected isGone_(): boolean {
    return this.isLoaded_ && !this.run_;
  }

  protected getTitle_(): string {
    return this.run_?.program || loadTimeData.getString('agentsHistory');
  }

  protected getProfile_(): string {
    return loadTimeData.getStringF(
        this.run_!.hasProfile ? 'agentsHistoryProfile' :
                                'agentsHistoryOldProfile',
        this.run_!.profile);
  }

  protected getTabs_(): string[] {
    return [
      loadTimeData.getString('agentsHistorySteps'),
      loadTimeData.getStringF('agentsHistorySites', this.run_!.sites.length),
    ];
  }

  protected getColors_(): Record<string, string> {
    return getSpaceColors(this.state);
  }

  protected getColor_(site: VisitedSite): string {
    return `--space-color: ${this.getColors_()[site.space] || 'currentColor'}`;
  }

  private countNotable_(): number {
    return this.run_!.steps.filter(step => step.kind).length;
  }

  // Whether there are both usual steps and the others.
  protected canChooseSteps_(): boolean {
    const notable = this.countNotable_();
    return notable > 0 && notable < this.run_!.steps.length;
  }

  protected getAllStepsText_(): string {
    return loadTimeData.getStringF(
        'agentsHistoryAllSteps', this.run_!.steps.length);
  }

  protected getNotableText_(): string {
    return loadTimeData.getStringF(
        'agentsHistoryNotable', this.countNotable_());
  }

  protected getRestText_(): string {
    return loadTimeData.getStringF('agentsHistoryRest', this.countLeft_());
  }

  private getFiltered_(): AgentStep[] {
    return this.run_!.steps.filter(
        step => (!this.isNotableOnly_ || !!step.kind) &&
            (!this.site_ || step.place === this.site_.place));
  }

  protected getGroups_(): StepGroup[] {
    const groups: StepGroup[] = [];
    let place: string|null = null;
    for (const step of this.getFiltered_().slice(0, this.maxSteps_)) {
      if (step.place !== place) {
        place = step.place;
        const site = this.run_!.sites.find(site => site.place === place);
        groups.push({site, steps: []});
      }
      groups[groups.length - 1].steps.push(step);
    }
    return groups;
  }

  // Only when it changes, so that it isn't in every line.
  protected getTime_(steps: AgentStep[], i: number): string {
    const time = steps[i].time;
    return i && steps[i - 1].time === time ? '' : time;
  }

  protected countLeft_(): number {
    return this.getFiltered_().length - this.maxSteps_;
  }

  protected getSiteFilter_(): string {
    return loadTimeData.getStringF('agentsHistoryOnlySite', this.site_!.label);
  }

  protected getSiteMenuLabel_(site: VisitedSite): string {
    return loadTimeData.getStringF('agentsHistorySiteMenu', site.label);
  }

  protected onSelectedChanged_(e: CustomEvent<{value: RunTab}>) {
    this.tab_ = e.detail.value;
  }

  protected onAllClick_() {
    this.isNotableOnly_ = false;
    this.maxSteps_ = MANY_STEPS;
  }

  protected onNotableClick_() {
    this.isNotableOnly_ = true;
    this.maxSteps_ = MANY_STEPS;
  }

  protected async onSeeSite_(e: CustomEvent<VisitedSite>) {
    this.site_ = e.detail;
    this.isNotableOnly_ = false;
    this.maxSteps_ = MANY_STEPS;
    this.tab_ = RunTab.STEPS;
    // What had it isn't there anymore.
    await this.updateComplete;
    this.shadowRoot.querySelector<HTMLElement>('#everySite')!.focus();
  }

  protected onEverySiteClick_() {
    this.site_ = null;
    this.focusBackButton();
  }

  protected onRestClick_() {
    this.maxSteps_ += MANY_STEPS;
  }

  protected onMenuClick_(e: Event) {
    const button = e.currentTarget as HTMLElement;
    const site = this.run_!.sites.find(
        site => site.place === button.dataset['place'])!;
    this.$.menu.showAt(button, [site]);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-run': AgentRunElement;
  }
}

customElements.define(AgentRunElement.is, AgentRunElement);
