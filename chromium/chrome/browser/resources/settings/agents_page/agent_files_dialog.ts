// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import 'chrome://resources/cr_elements/cr_icon_button/cr_icon_button.js';
import 'chrome://resources/cr_elements/icons.html.js';

import type {CrDialogElement} from 'chrome://resources/cr_elements/cr_dialog/cr_dialog.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_files_dialog.css.js';
import {getHtml} from './agent_files_dialog.html.js';
import {AgentsBrowserProxyImpl} from './agents_browser_proxy.js';

export interface AgentFilesDialogElement {
  $: {
    dialog: CrDialogElement,
  };
}

/**
 * @fileoverview The files and folders that an agent can upload without asking.
 * It fires 'files-changed' with the new list.
 */
export class AgentFilesDialogElement extends CrLitElement {
  static get is() {
    return 'settings-agent-files-dialog';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      files: {type: Array},
      message_: {type: String},
    };
  }

  accessor files: string[] = [];
  protected accessor message_: string = '';

  protected getRemoveLabel_(file: string): string {
    return loadTimeData.getStringF('agentsRemoveSite', file);
  }

  protected onAddFolderClick_() {
    this.add_(/*isFolder=*/ true);
  }

  protected onAddFileClick_() {
    this.add_(/*isFolder=*/ false);
  }

  private async add_(isFolder: boolean) {
    const file =
        await AgentsBrowserProxyImpl.getInstance().selectFile(isFolder);
    this.message_ = '';
    if (file.notAllowed) {
      this.message_ = loadTimeData.getString('agentsFileNotAllowed');
    } else if (file.path && this.files.includes(file.path)) {
      this.message_ = loadTimeData.getStringF('agentsSiteRepeated', file.path);
    } else if (file.path) {
      this.fire('files-changed', [...this.files, file.path]);
    }
  }

  protected onRemoveClick_(e: Event) {
    const removed = (e.currentTarget as HTMLElement).dataset['file']!;
    this.message_ = '';
    this.fire('files-changed', this.files.filter(file => file !== removed));
  }

  protected onDoneClick_() {
    this.$.dialog.close();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-files-dialog': AgentFilesDialogElement;
  }
}

customElements.define(AgentFilesDialogElement.is, AgentFilesDialogElement);
