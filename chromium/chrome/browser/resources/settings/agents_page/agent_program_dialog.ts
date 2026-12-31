// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_checkbox/cr_checkbox.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';

import type {CrDialogElement} from 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_program_dialog.css.js';
import {getHtml} from './agent_program_dialog.html.js';
import type {AgentProfile, AgentProgram} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl, AskPlace, MODE_TEXTS, ProgramMode} from './agents_browser_proxy.js';

export interface AgentProgramDialogElement {
  $: {
    dialog: CrDialogElement,
  };
}

/**
 * @fileoverview The profiles of a program that is connected, and how much
 * and where it asks the person. It fires 'program-removed' with its name if the
 * person removes it.
 */
export class AgentProgramDialogElement extends CrLitElement {
  static get is() {
    return 'settings-agent-program-dialog';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      program: {type: Object},
      profiles: {type: Array},
      name_: {type: String},
      profile_: {type: String},
      otherProfiles_: {type: Array},
      askPlace_: {type: String},
      mode_: {type: String},
    };
  }

  accessor program: AgentProgram|null = null;
  accessor profiles: AgentProfile[] = [];
  protected accessor name_: string = '';
  protected accessor profile_: string = '';
  protected accessor otherProfiles_: string[] = [];
  protected accessor askPlace_: AskPlace = AskPlace.PROGRAM;
  protected accessor mode_: ProgramMode = ProgramMode.SUPERVISED;

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);

    if (changedProperties.has('program') && !this.profile_) {
      this.name_ = this.program!.name;
      this.profile_ = this.program!.profile;
      this.otherProfiles_ = this.program!.otherProfiles;
      this.askPlace_ = this.program!.askPlace;
      this.mode_ = this.program!.mode;
    }
  }

  protected getTitle_(): string {
    return loadTimeData.getStringF('agentsEditProgram', this.program!.name);
  }

  protected getOpenerText_(opener: string): string {
    return loadTimeData.getStringF('agentsOpenedBy', opener);
  }

  protected getAskPlaces_(): Array<{value: AskPlace, text: string}> {
    return [
      {
        value: AskPlace.MUNKIN,
        text: loadTimeData.getString('agentsPlaceMunkin'),
      },
      {
        value: AskPlace.PROGRAM,
        text: loadTimeData.getString('agentsPlaceProgram'),
      },
      {
        value: AskPlace.PROGRAM_FOR_ALL,
        text: loadTimeData.getString('agentsPlaceAll'),
      },
    ];
  }

  protected getAskPlaceHelp_(): string {
    switch (this.askPlace_) {
      case AskPlace.MUNKIN:
        return loadTimeData.getString('agentsPlaceMunkinHelp');
      case AskPlace.PROGRAM:
        return loadTimeData.getString('agentsPlaceProgramHelp');
      case AskPlace.PROGRAM_FOR_ALL:
        return loadTimeData.getString('agentsPlaceAllHelp');
    }
  }

  protected isAskPlaceWarning_(): boolean {
    return this.askPlace_ === AskPlace.PROGRAM_FOR_ALL;
  }

  protected getModes_(): Array<{value: string, text: string}> {
    return Object.entries(MODE_TEXTS).map(
        ([value, {name}]) => ({value, text: loadTimeData.getString(name)}));
  }

  protected getModeHelp_(): string {
    return loadTimeData.getString(MODE_TEXTS[this.mode_].help);
  }

  protected isModeWarning_(): boolean {
    return this.mode_ === ProgramMode.FULL;
  }

  protected getOthers_(): AgentProfile[] {
    return this.profiles.filter(profile => profile.id !== this.profile_);
  }

  protected onNameValueChanged_(e: CustomEvent<{value: string}>) {
    this.name_ = e.detail.value;
  }

  protected onProfileChange_(e: Event) {
    this.profile_ = (e.target as HTMLSelectElement).value;
  }

  protected onAskPlaceChange_(e: Event) {
    this.askPlace_ = (e.target as HTMLSelectElement).value as AskPlace;
  }

  protected onModeChange_(e: Event) {
    this.mode_ = (e.target as HTMLSelectElement).value as ProgramMode;
  }

  protected onOtherCheckedChanged_(e: CustomEvent<{value: boolean}>) {
    const id = (e.currentTarget as HTMLElement).dataset['id']!;
    const others = this.otherProfiles_.filter(other => other !== id);
    this.otherProfiles_ = e.detail.value ? [...others, id] : others;
  }

  protected onRemoveClick_() {
    AgentsBrowserProxyImpl.getInstance().removeProgram(this.program!.id);
    this.fire('program-removed', this.program!.name);
    this.$.dialog.close();
  }

  protected onDoneClick_() {
    AgentsBrowserProxyImpl.getInstance().editProgram(
        this.program!.id, this.name_.trim(), this.profile_,
        this.otherProfiles_, this.askPlace_, this.mode_);
    this.$.dialog.close();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-program-dialog': AgentProgramDialogElement;
  }
}

customElements.define(AgentProgramDialogElement.is, AgentProgramDialogElement);
