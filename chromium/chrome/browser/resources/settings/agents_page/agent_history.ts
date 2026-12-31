// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_checkbox/cr_checkbox.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import 'chrome://resources/cr_elements/cr_icon/cr_icon.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import 'chrome://resources/cr_elements/cr_tabs/cr_tabs.js';
import 'chrome://resources/cr_elements/cr_toast/cr_toast.js';
import 'chrome://resources/cr_elements/icons.html.js';
import '../settings_page/settings_subpage.js';
import './agent_sites.js';

import type {CrCheckboxElement} from 'chrome://resources/cr_elements/cr_checkbox/cr_checkbox.js';
import type {CrDialogElement} from 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import type {CrToastElement} from 'chrome://resources/cr_elements/cr_toast/cr_toast.js';
import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {focusWithoutInk} from 'chrome://resources/js/focus_without_ink.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {FocusConfig} from '../focus_config.js';
import {loadTimeData} from '../i18n_setup.js';
import {routes} from '../route.js';
import type {Route} from '../router.js';
import {Router} from '../router.js';
import {SettingsViewMixinLit} from '../settings_page/settings_view_mixin_lit.js';

import {getCss} from './agent_history.css.js';
import {getHtml} from './agent_history.html.js';
import type {AgentRun, AgentsState, VisitedSite} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl, getSpaceColors} from './agents_browser_proxy.js';

// How many are shown at first, and each time that the person wants more.
const MANY_RUNS = 30;

export enum HistoryTab {
  RUNS = 0,
  SITES = 1,
}

export interface AgentHistoryElement {
  $: {
    toast: CrToastElement,
  };
}

const AgentHistoryElementBase =
    SettingsViewMixinLit(WebUiListenerMixinLit(CrLitElement));

/** @fileoverview What the agents have done, and where they have been. */
export class AgentHistoryElement extends AgentHistoryElementBase {
  static get is() {
    return 'settings-agent-history';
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
      runs_: {type: Array},
      sites_: {type: Array},
      isLoaded_: {type: Boolean},
      tab_: {type: Number},
      program_: {type: String},
      isNotableOnly_: {type: Boolean},
      site_: {type: Object},
      maxRuns_: {type: Number},
      isDeleting_: {type: Boolean},
    };
  }

  accessor state: AgentsState|null = null;
  protected accessor runs_: AgentRun[] = [];
  protected accessor sites_: VisitedSite[] = [];
  protected accessor isLoaded_: boolean = false;
  protected accessor tab_: HistoryTab = HistoryTab.RUNS;
  // The filters: the program to show, or empty for all of them, whether it has
  // to have something to look at, and a site.
  protected accessor program_: string = '';
  protected accessor isNotableOnly_: boolean = false;
  protected accessor site_: VisitedSite|null = null;
  protected accessor maxRuns_: number = MANY_RUNS;
  protected accessor isDeleting_: boolean = false;
  // The id of the run that was opened last.
  private opened_: string = '';
  private isLoading_: boolean = false;
  // Whether there's more than what is shown.
  private isOld_: boolean = false;

  override connectedCallback() {
    super.connectedCallback();

    const loadIfShown = () => {
      if (Router.getInstance().getCurrentRoute() === routes.AGENTS_HISTORY) {
        this.load_();
      }
    };
    this.addWebUiListener('agents-worked', loadIfShown);
    // The sites may be in other lists now.
    this.addWebUiListener('agents-changed', loadIfShown);
  }

  override currentRouteChanged(newRoute: Route, oldRoute?: Route) {
    super.currentRouteChanged(newRoute, oldRoute);

    if (newRoute === routes.AGENTS_HISTORY) {
      this.load_();
    }
  }

  override focusBackButton() {
    this.shadowRoot.querySelector('settings-subpage')!.focusBackButton();
  }

  override getFocusConfig(): FocusConfig {
    return new Map([[
      routes.AGENTS_RUN.path,
      () => {
        const run = this.shadowRoot.querySelector<HTMLElement>(
            `.run[data-id="${CSS.escape(this.opened_)}"]`);
        if (run) {
          focusWithoutInk(run);
        }
      },
    ]]);
  }

  private async load_() {
    this.isOld_ = true;
    if (this.isLoading_) {
      return;
    }
    this.isLoading_ = true;
    while (this.isOld_) {
      this.isOld_ = false;
      const history = await AgentsBrowserProxyImpl.getInstance().getRuns();
      this.runs_ = history.runs;
      this.sites_ = history.sites;
    }
    this.isLoading_ = false;
    this.isLoaded_ = true;
    if (!this.getPrograms_().includes(this.program_)) {
      this.program_ = '';
    }
  }

  protected isEmpty_(): boolean {
    return this.isLoaded_ && !this.runs_.length;
  }

  protected getTabs_(): string[] {
    return [
      loadTimeData.getString('agentsHistoryRuns'),
      loadTimeData.getString('agentsHistoryAllSites'),
    ];
  }

  protected getColors_(): Record<string, string> {
    return getSpaceColors(this.state);
  }

  protected getPrograms_(): string[] {
    return [...new Set(this.runs_.map(run => run.program))].sort();
  }

  // Whether there's something to look at in it.
  protected hasNotable_(run: AgentRun): boolean {
    return run.isWorking || !!run.failures || !!run.questions || !!run.files;
  }

  private getFiltered_(): AgentRun[] {
    return this.runs_.filter(
        run => (!this.program_ || run.program === this.program_) &&
            (!this.isNotableOnly_ || this.hasNotable_(run)) &&
            (!this.site_ || run.places.includes(this.site_.place)));
  }

  protected getShown_(): Array<{run: AgentRun, startsDay: boolean}> {
    return this.getFiltered_()
        .slice(0, this.maxRuns_)
        .map((run, i, all) => ({
               run,
               startsDay: !i || all[i - 1].day !== run.day,
             }));
  }

  protected hasMoreRuns_(): boolean {
    return this.getFiltered_().length > this.maxRuns_;
  }

  protected hasNoMatch_(): boolean {
    return !!this.runs_.length && !this.getFiltered_().length;
  }

  protected getSiteFilter_(): string {
    return loadTimeData.getStringF('agentsHistoryOnlySite', this.site_!.label);
  }

  protected onSelectedChanged_(e: CustomEvent<{value: HistoryTab}>) {
    this.tab_ = e.detail.value;
  }

  protected onProgramChange_(e: Event) {
    this.program_ = (e.target as HTMLSelectElement).value;
    this.maxRuns_ = MANY_RUNS;
  }

  protected onNotableOnlyChange_(e: Event) {
    this.isNotableOnly_ = (e.target as CrCheckboxElement).checked;
    this.maxRuns_ = MANY_RUNS;
  }

  protected async onSeeSite_(e: CustomEvent<VisitedSite>) {
    this.site_ = e.detail;
    this.program_ = '';
    this.isNotableOnly_ = false;
    this.maxRuns_ = MANY_RUNS;
    this.tab_ = HistoryTab.RUNS;
    // What had it isn't there anymore.
    await this.updateComplete;
    this.shadowRoot.querySelector<HTMLElement>('#everySite')!.focus();
  }

  protected onClearClick_() {
    this.site_ = null;
    this.program_ = '';
    this.isNotableOnly_ = false;
    this.shadowRoot.querySelector<HTMLElement>('#program')!.focus();
  }

  protected onEverySiteClick_() {
    this.site_ = null;
    this.shadowRoot.querySelector<HTMLElement>('#program')!.focus();
  }

  protected onOlderClick_() {
    this.maxRuns_ += MANY_RUNS;
  }

  protected onRunClick_(e: Event) {
    this.opened_ = (e.currentTarget as HTMLElement).dataset['id']!;
    Router.getInstance().navigateTo(
        routes.AGENTS_RUN, new URLSearchParams({id: this.opened_}));
  }

  protected getDeleteName_(program: string): string {
    return loadTimeData.getStringF('agentsHistoryDeleteOne', program);
  }

  protected onDeleteClick_() {
    this.isDeleting_ = true;
  }

  private getDialog_(): CrDialogElement {
    return this.shadowRoot.querySelector('cr-dialog')!;
  }

  protected onDialogClose_() {
    this.isDeleting_ = false;
  }

  protected onCancelClick_() {
    this.getDialog_().cancel();
  }

  protected async onConfirmClick_() {
    const program =
        this.shadowRoot.querySelector<HTMLSelectElement>('#what')!.value;
    this.getDialog_().close();
    await AgentsBrowserProxyImpl.getInstance().deleteRuns(program);
    await this.load_();
    this.$.toast.show();
    this.focusBackButton();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-history': AgentHistoryElement;
  }
}

customElements.define(AgentHistoryElement.is, AgentHistoryElement);
