// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';

import type {CrDialogElement} from 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_connect_dialog.css.js';
import {getHtml} from './agent_connect_dialog.html.js';
import type {AgentsState, ConnectResult} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl} from './agents_browser_proxy.js';

export interface AgentConnectDialogElement {
  $: {
    dialog: CrDialogElement,
  };
}

/** @fileoverview Lets a program use the browser, with one of the profiles. */
export class AgentConnectDialogElement extends CrLitElement {
  static get is() {
    return 'settings-agent-connect-dialog';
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
      kind_: {type: String},
      name_: {type: String},
      profile_: {type: String},
      isConnecting_: {type: Boolean},
      result_: {type: Object},
      copied_: {type: String},
    };
  }

  accessor state: AgentsState|null = null;
  // The one of a program that is installed, or nothing for another one.
  protected accessor kind_: string = '';
  protected accessor name_: string = '';
  protected accessor profile_: string = '';
  protected accessor isConnecting_: boolean = false;
  protected accessor result_: ConnectResult|null = null;
  // The text that is in the clipboard.
  protected accessor copied_: string = '';

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);

    if (changedProperties.has('state') && !this.profile_) {
      this.profile_ = this.state!.profiles[0]?.id || '';
      this.setKind_(this.state!.installed[0]?.id || '');
    }
  }

  private setKind_(kind: string) {
    this.kind_ = kind;
    this.name_ =
        this.state!.installed.find(program => program.id === kind)?.name || '';
  }

  protected isProfileEmpty_(): boolean {
    const profile =
        this.state!.profiles.find(profile => profile.id === this.profile_);
    return !!profile &&
        !this.state!.spaces.some(
            space =>
                (profile.spaces[space.id]?.access || 'none') !== 'none');
  }

  protected getConnectingText_(): string {
    return loadTimeData.getStringF('agentsConnecting', this.name_.trim());
  }

  protected getResultText_(): string {
    if (this.result_!.wasAdded) {
      return loadTimeData.getStringF('agentsConnected', this.name_.trim());
    }
    return this.kind_ ?
        loadTimeData.getStringF('agentsNotAdded', this.name_.trim()) :
        loadTimeData.getString('agentsAddYourself');
  }

  protected getCopyLabel_(text: string): string {
    return loadTimeData.getString(
        this.copied_ === text ? 'agentsCopied' : 'agentsCopy');
  }

  protected onKindChange_(e: Event) {
    this.setKind_((e.target as HTMLSelectElement).value);
  }

  protected onNameValueChanged_(e: CustomEvent<{value: string}>) {
    this.name_ = e.detail.value;
  }

  protected onProfileChange_(e: Event) {
    this.profile_ = (e.target as HTMLSelectElement).value;
  }

  protected async onCopyClick_(e: Event) {
    const text = (e.currentTarget as HTMLElement).dataset['text']!;
    await navigator.clipboard.writeText(text);
    this.copied_ = text;
  }

  protected onCloseClick_() {
    this.$.dialog.close();
  }

  protected async onConnectClick_() {
    this.isConnecting_ = true;
    this.result_ = await AgentsBrowserProxyImpl.getInstance().connectProgram(
        this.kind_, this.name_.trim(), this.profile_);
    this.isConnecting_ = false;
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-connect-dialog': AgentConnectDialogElement;
  }
}

customElements.define(AgentConnectDialogElement.is, AgentConnectDialogElement);
