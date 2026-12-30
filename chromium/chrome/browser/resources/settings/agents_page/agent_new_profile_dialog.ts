// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';
import 'chrome://resources/cr_elements/cr_radio_button/cr_radio_button.js';
import 'chrome://resources/cr_elements/cr_radio_group/cr_radio_group.js';

import type {CrDialogElement} from 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import type {CrInputElement} from 'chrome://resources/cr_elements/cr_input/cr_input.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_new_profile_dialog.css.js';
import {getHtml} from './agent_new_profile_dialog.html.js';
import {getNameError} from './agent_permissions.js';
import type {AgentProfile} from './agents_browser_proxy.js';

export interface AgentNewProfileDialogElement {
  $: {
    dialog: CrDialogElement,
    name: CrInputElement,
  };
}

interface Template {
  id: string;
  name: string;
  description: string;
  changes: Partial<AgentProfile>;
}

// The same as the ones that a new Munkin comes with, see agents_service.cc.
const TEMPLATES: Template[] = [
  {
    id: 'read',
    name: loadTimeData.getString('agentsFirstRead'),
    description: loadTimeData.getString('agentsFirstReadDescription'),
    changes:
        {uploads: 'none', asks_to_download: false, asks_to_send_forms: false},
  },
  {
    id: 'ask',
    name: loadTimeData.getString('agentsFirstAsk'),
    description: loadTimeData.getString('agentsFirstAskDescription'),
    changes: {},
  },
  {
    id: 'list',
    name: loadTimeData.getString('agentsFirstList'),
    description: loadTimeData.getString('agentsFirstListDescription'),
    changes: {asks_by_default: false},
  },
];

/** @fileoverview It fires 'profile-created' with the new AgentProfile. */
export class AgentNewProfileDialogElement extends CrLitElement {
  static get is() {
    return 'settings-agent-new-profile-dialog';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      names: {type: Array},
      name_: {type: String},
      template_: {type: String},
      error_: {type: String},
    };
  }

  // The ones that other profiles have.
  accessor names: string[] = [];
  protected accessor name_: string = '';
  protected accessor template_: string = 'ask';
  protected accessor error_: string = '';
  protected templates_: Template[] = TEMPLATES;

  protected onNameValueChanged_(e: CustomEvent<{value: string}>) {
    this.name_ = e.detail.value;
    this.error_ = '';
  }

  protected onTemplateSelectedChanged_(e: CustomEvent<{value: string}>) {
    this.template_ = e.detail.value;
  }

  protected onCancelClick_() {
    this.$.dialog.cancel();
  }

  protected onCreateClick_() {
    this.error_ = getNameError(this.name_, this.names);
    if (this.error_) {
      this.$.name.focus();
      return;
    }
    const template =
        this.templates_.find(template => template.id === this.template_)!;
    const profile: AgentProfile = {
      id: crypto.randomUUID(),
      name: this.name_.trim(),
      spaces: {},
      asks_by_default: true,
      uploads: 'ask',
      files: [],
      asks_to_download: true,
      asks_to_send_forms: true,
      takes_tabs: false,
      max_pages: 6,
      ...template.changes,
    };
    this.fire('profile-created', profile);
    this.$.dialog.close();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-new-profile-dialog': AgentNewProfileDialogElement;
  }
}

customElements.define(
    AgentNewProfileDialogElement.is, AgentNewProfileDialogElement);
