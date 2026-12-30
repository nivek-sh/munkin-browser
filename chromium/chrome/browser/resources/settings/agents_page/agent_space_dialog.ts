// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import './agent_choice.js';
import './agent_site_list.js';

import type {CrDialogElement} from 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import type {AgentChoiceOption} from './agent_choice.js';
import {getPermissions, getSharingSpaces, hasOwnContainer, joinNames, lacksContainer} from './agent_permissions.js';
import type {SitesChange} from './agent_site_list.js';
import {getCss} from './agent_space_dialog.css.js';
import {getHtml} from './agent_space_dialog.html.js';
import type {AgentProfile, AgentSpace, SpacePermissions} from './agents_browser_proxy.js';

export interface AgentSpaceDialogElement {
  $: {
    dialog: CrDialogElement,
  };
}

/**
 * @fileoverview The sites and the sessions of a space in a profile. Each change
 * fires 'permissions-changed' with the new SpacePermissions.
 */
export class AgentSpaceDialogElement extends CrLitElement {
  static get is() {
    return 'settings-agent-space-dialog';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      profile: {type: Object},
      space: {type: Object},
      spaces: {type: Array},
      labels: {type: Object},
    };
  }

  accessor profile: AgentProfile|null = null;
  accessor space: AgentSpace|null = null;
  accessor spaces: AgentSpace[] = [];
  accessor labels: Record<string, string> = {};

  protected getPermissions_(): SpacePermissions {
    return getPermissions(this.profile!, this.space!.id);
  }

  protected canAct_(): boolean {
    return this.getPermissions_().access === 'act';
  }

  protected getTitle_(): string {
    return loadTimeData.getStringF(
        this.canAct_() ? 'agentsSpaceCanAct' : 'agentsSpaceCanRead',
        this.space!.name);
  }

  protected getAllowedTitle_(): string {
    return loadTimeData.getString(
        this.canAct_() ? 'agentsGoesWithoutAsking' :
                         'agentsReadsWithoutAsking');
  }

  protected getBlockedTitle_(): string {
    return loadTimeData.getString(
        this.canAct_() ? 'agentsNeverGoes' : 'agentsNeverReads');
  }

  protected getOtherSitesOptions_(): AgentChoiceOption[] {
    return [
      {value: 'ask', label: loadTimeData.getString('agentsAsksMe')},
      {
        value: 'block',
        label: loadTimeData.getString(
            this.canAct_() ? 'agentsDoesNotGo' : 'agentsDoesNotRead'),
      },
    ];
  }

  protected getSessionsOptions_(): AgentChoiceOption[] {
    return [
      {value: 'space', label: loadTimeData.getString('agentsSessionsSpace')},
      {
        value: 'container',
        label: loadTimeData.getString('agentsSessionsContainer'),
      },
    ];
  }

  protected hasOwnContainer_(): boolean {
    return hasOwnContainer(this.space!, this.spaces);
  }

  protected lacksContainer_(): boolean {
    return lacksContainer(this.getPermissions_(), this.space!, this.spaces);
  }

  protected getSessionsText_(): string {
    if (this.lacksContainer_()) {
      return loadTimeData.getString('agentsSessionsMissing');
    }
    const sharing = getSharingSpaces(this.space!, this.spaces);
    if (!sharing.length) {
      return loadTimeData.getString('agentsSessionsNotShared');
    }
    const shared = loadTimeData.getStringF(
        'agentsSessionsShared', joinNames(sharing.map(space => space.name)));
    const withoutAccess = this.getSharingWithoutAccess_();
    return withoutAccess.length ?
        `${shared} ${
            loadTimeData.getStringF(
                'agentsSessionsSharedWithoutAccess',
                joinNames(withoutAccess.map(space => space.name)))}` :
        shared;
  }

  protected isSessionsTextWarning_(): boolean {
    return this.lacksContainer_() || !!this.getSharingWithoutAccess_().length;
  }

  private getSharingWithoutAccess_(): AgentSpace[] {
    return getSharingSpaces(this.space!, this.spaces)
        .filter(
            space =>
                getPermissions(this.profile!, space.id).access === 'none');
  }

  protected onAllowedSitesChanged_(e: CustomEvent<SitesChange>) {
    this.change_({allowed: e.detail.sites, blocked: e.detail.otherSites});
  }

  protected onBlockedSitesChanged_(e: CustomEvent<SitesChange>) {
    this.change_({blocked: e.detail.sites, allowed: e.detail.otherSites});
  }

  protected onOtherSitesChoiceChanged_(e: CustomEvent<string>) {
    this.change_({asks: e.detail === 'ask'});
  }

  protected onSessionsChoiceChanged_(e: CustomEvent<string>) {
    this.change_({requires_container: e.detail === 'container'});
  }

  protected onDoneClick_() {
    this.$.dialog.close();
  }

  private change_(change: Partial<SpacePermissions>) {
    this.fire('permissions-changed', {...this.getPermissions_(), ...change});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-space-dialog': AgentSpaceDialogElement;
  }
}

customElements.define(AgentSpaceDialogElement.is, AgentSpaceDialogElement);
