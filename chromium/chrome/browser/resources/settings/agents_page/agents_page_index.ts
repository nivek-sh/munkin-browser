// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_view_manager/cr_view_manager.js';
import '../settings_page/settings_section.js';
import './agent_history.js';
import './agent_history_card.js';
import './agent_profiles.js';
import './agent_programs.js';
import './agent_run.js';
import './agent_site_list.js';
import './agent_work.js';

import type {CrViewManagerElement} from 'chrome://resources/cr_elements/cr_view_manager/cr_view_manager.js';
import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {routes} from '../route.js';
import type {Route, SettingsRoutes} from '../router.js';
import {RouteObserverMixinLit} from '../router.js';
import type {SettingsPlugin} from '../settings_main/settings_plugin.js';
import {SearchableViewContainerMixinLit} from '../settings_page/searchable_view_container_mixin_lit.js';

import type {SitesChange} from './agent_site_list.js';
import type {AgentsState} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl} from './agents_browser_proxy.js';
import {getCss} from './agents_page_index.css.js';
import {getHtml} from './agents_page_index.html.js';

export interface SettingsAgentsPageIndexElement {
  $: {
    viewManager: CrViewManagerElement,
  };
}

const SettingsAgentsPageIndexElementBase = SearchableViewContainerMixinLit(
    RouteObserverMixinLit(WebUiListenerMixinLit(CrLitElement)));

/** @fileoverview The page of the programs that use the browser. */
export class SettingsAgentsPageIndexElement extends
    SettingsAgentsPageIndexElementBase implements SettingsPlugin {
  static get is() {
    return 'settings-agents-page-index';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      state_: {type: Object},
      routes_: {type: Object},
    };
  }

  protected accessor state_: AgentsState|null = null;
  protected accessor routes_: SettingsRoutes = routes;

  override connectedCallback() {
    super.connectedCallback();

    const setState = (state: AgentsState) => {
      this.state_ = state;
    };
    this.addWebUiListener('agents-changed', setState);
    AgentsBrowserProxyImpl.getInstance().getState().then(setState);
  }

  override currentRouteChanged(newRoute: Route, oldRoute?: Route) {
    super.currentRouteChanged(newRoute, oldRoute);

    // The children have to know the route before they're shown.
    queueMicrotask(() => {
      if (newRoute === routes.AGENTS || newRoute === routes.BASIC) {
        this.$.viewManager.switchViews(
            ['programs', 'profiles', 'work', 'history', 'blocked'],
            'no-animation', 'no-animation');
      } else if (newRoute === routes.AGENTS_HISTORY) {
        this.$.viewManager.switchViews(
            ['historyPage'], 'no-animation', 'no-animation');
      } else if (newRoute === routes.AGENTS_RUN) {
        this.$.viewManager.switchViews(
            ['runPage'], 'no-animation', 'no-animation');
      }
    });
  }

  protected onBlockedSitesChanged_(e: CustomEvent<SitesChange>) {
    this.state_ = {...this.state_!, blockedSites: e.detail.sites};
    AgentsBrowserProxyImpl.getInstance().setBlockedSites(e.detail.sites);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agents-page-index': SettingsAgentsPageIndexElement;
  }
}

customElements.define(
    SettingsAgentsPageIndexElement.is, SettingsAgentsPageIndexElement);
