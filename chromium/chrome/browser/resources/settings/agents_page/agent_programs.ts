// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_link_row/cr_link_row.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import '../settings_page/settings_section.js';
import './agent_connect_dialog.js';
import './agent_program_dialog.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_programs.css.js';
import {getHtml} from './agent_programs.html.js';
import type {AgentProgram, AgentsState} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl, MODE_TEXTS, ProgramMode} from './agents_browser_proxy.js';

/** @fileoverview The programs that can use the browser. */
export class AgentProgramsElement extends CrLitElement {
  static get is() {
    return 'settings-agent-programs';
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
      isConnecting_: {type: Boolean},
      edited_: {type: String},
      message_: {type: String},
    };
  }

  accessor state: AgentsState|null = null;
  protected accessor isConnecting_: boolean = false;
  // The id of the one with its dialog open.
  protected accessor edited_: string = '';
  protected accessor message_: string = '';

  protected getEdited_(): AgentProgram|undefined {
    return this.state!.programs.find(program => program.id === this.edited_);
  }

  protected getDescription_(program: AgentProgram): string {
    const profile = this.state!.profiles.find(
        profile => profile.id === program.profile);
    let use = loadTimeData.getString('agentsNeverUsed');
    if (program.openers.length) {
      use = loadTimeData.getString('agentsConnectedNow');
    } else if (program.lastUsed) {
      use = loadTimeData.getStringF('agentsUsed', program.lastUsed);
    }
    // The usual one is only one more thing to read.
    const mode = program.mode === ProgramMode.SUPERVISED ?
        '' :
        loadTimeData.getString(MODE_TEXTS[program.mode].name);
    return [profile?.name, mode, use].filter(text => text).join(' · ');
  }

  protected hasNoPrograms_(): boolean {
    return !this.message_ && !this.state!.programs.length;
  }

  protected getEditLabel_(program: AgentProgram): string {
    return loadTimeData.getStringF('agentsEditProgram', program.name);
  }

  protected onToggleChange_(e: CustomEvent<boolean>) {
    AgentsBrowserProxyImpl.getInstance().setOn(e.detail);
  }

  protected onConnectClick_() {
    this.message_ = '';
    this.isConnecting_ = true;
  }

  protected onConnectClose_() {
    this.isConnecting_ = false;
  }

  protected onProgramClick_(e: Event) {
    this.message_ = '';
    this.edited_ = (e.currentTarget as HTMLElement).dataset['id']!;
  }

  protected onProgramClose_() {
    this.edited_ = '';
  }

  protected onProgramRemoved_(e: CustomEvent<string>) {
    this.message_ = loadTimeData.getStringF('agentsProgramRemoved', e.detail);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-programs': AgentProgramsElement;
  }
}

customElements.define(AgentProgramsElement.is, AgentProgramsElement);
