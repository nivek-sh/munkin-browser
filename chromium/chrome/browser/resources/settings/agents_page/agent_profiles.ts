// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import 'chrome://resources/cr_elements/cr_button/cr_button.js';
import 'chrome://resources/cr_elements/cr_icon/cr_icon.js';
import 'chrome://resources/cr_elements/cr_input/cr_input.js';
import 'chrome://resources/cr_elements/cr_toggle/cr_toggle.js';
import 'chrome://resources/cr_elements/icons.html.js';
import '../settings_page/settings_section.js';
import './agent_ai.js';
import './agent_choice.js';
import './agent_files_dialog.js';
import './agent_new_profile_dialog.js';
import './agent_space_dialog.js';

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import type {AgentChoiceOption} from './agent_choice.js';
import {getNameError, getPermissions, getSharingSpaces, joinNames, lacksContainer, shortenList} from './agent_permissions.js';
import {getCss} from './agent_profiles.css.js';
import {getHtml} from './agent_profiles.html.js';
import type {AgentProfile, AgentSpace, AgentsState, AiChoice, SpaceAccess, SpacePermissions} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl, MAX_PAGES} from './agents_browser_proxy.js';

// A piece of the text that sums up a space.
export interface SummaryPart {
  text: string;
  // Whether it's something that the person may not have meant.
  isWarning?: boolean;
}

/**
 * @fileoverview The profiles of the agents, one at a time. Everything is saved
 * at once. Nothing changes its height, so what's below is always in its place.
 */
export class AgentProfilesElement extends CrLitElement {
  static get is() {
    return 'settings-agent-profiles';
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
      profiles_: {type: Array},
      selected_: {type: String},
      dialog_: {type: String},
      editedSpace_: {type: String},
      isRenaming_: {type: Boolean},
      name_: {type: String},
      message_: {type: String},
      isError_: {type: Boolean},
      undo_: {type: Object},
      accessOptions_: {type: Array},
      uploadOptions_: {type: Array},
      askOptions_: {type: Array},
    };
  }

  accessor state: AgentsState|null = null;
  // They change before the browser says so, to not lose what's done quickly.
  protected accessor profiles_: AgentProfile[] = [];
  protected accessor selected_: string = '';
  protected accessor dialog_: ''|'space'|'files'|'new' = '';
  protected accessor editedSpace_: string = '';
  protected accessor isRenaming_: boolean = false;
  protected accessor name_: string = '';
  protected accessor message_: string = '';
  protected accessor isError_: boolean = false;
  protected accessor undo_: (() => void)|null = null;

  protected accessor accessOptions_: AgentChoiceOption[] = [
    {
      value: 'none',
      label: loadTimeData.getString('agentsAccessNo'),
      description: loadTimeData.getString('agentsAccessNoAccname'),
    },
    {value: 'read', label: loadTimeData.getString('agentsAccessRead')},
    {value: 'act', label: loadTimeData.getString('agentsAccessAct')},
  ];

  protected accessor uploadOptions_: AgentChoiceOption[] = [
    {value: 'ask', label: loadTimeData.getString('agentsAskMe')},
    {value: 'listed', label: loadTimeData.getString('agentsUploadsListed')},
    {value: 'none', label: loadTimeData.getString('agentsUploadsNone')},
  ];

  protected accessor askOptions_: AgentChoiceOption[] = [
    {value: 'ask', label: loadTimeData.getString('agentsAskMe')},
    {value: 'block', label: loadTimeData.getString('agentsBlock')},
  ];

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);

    if (changedProperties.has('state')) {
      this.profiles_ = this.state!.profiles;
    }
    if (!this.profiles_.some(profile => profile.id === this.selected_)) {
      this.selected_ = this.profiles_[0]?.id || '';
    }
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);

    const changed = changedProperties as PropertyValues;
    if (changed.has('isRenaming_') && this.isRenaming_) {
      const input = this.shadowRoot.querySelector('cr-input')!;
      input.focus();
      input.select();
    }
  }

  protected getProfile_(): AgentProfile {
    return this.profiles_.find(profile => profile.id === this.selected_)!;
  }

  protected getEditedSpace_(): AgentSpace|undefined {
    return this.state!.spaces.find(space => space.id === this.editedSpace_);
  }

  protected getOtherNames_(isNew: boolean): string[] {
    return this.profiles_
        .filter(profile => isNew || profile.id !== this.selected_)
        .map(profile => profile.name);
  }

  private getUsers_(): string[] {
    return this.state!.programs
        .filter(
            program => program.profile === this.selected_ ||
                program.otherProfiles.includes(this.selected_))
        .map(program => program.name);
  }

  // The state of the whole profile, below its name.

  protected getStatus_(): string {
    const users = this.getUsers_();
    const count =
        this.state!.spaces
            .filter(space => this.getPermissions_(space).access !== 'none')
            .length;
    return `${
        users.length ?
            loadTimeData.getStringF('agentsUsedBy', joinNames(users)) :
            loadTimeData.getString('agentsUsedByNone')} · ${
        loadTimeData.getStringF(
            'agentsSpacesCount', count, this.state!.spaces.length)}`;
  }

  protected countWarnings_(): number {
    return this.state!.spaces.reduce(
        (count, space) => count +
            this.getSummary_(space).flat().filter(part => part.isWarning)
                .length,
        this.lacksFiles_() ? 1 : 0);
  }

  protected getWarningsText_(): string {
    return loadTimeData.getStringF('agentsToCheck', this.countWarnings_());
  }

  protected onWarningsClick_() {
    const space = this.state!.spaces.find(
        space => this.getSummary_(space).flat().some(part => part.isWarning));
    const target = this.shadowRoot.querySelector<HTMLElement>(
        space ? `.summary[data-space="${CSS.escape(space.id)}"]` : '#files')!;
    target.focus();
    target.scrollIntoView({block: 'nearest'});
  }

  // What runs it.

  protected getAi_(): AiChoice {
    const {ai} = this.getProfile_();
    const {installed, defaultAi} = this.state!;
    return ai && installed.some(program => program.id === ai.program) ?
        ai :
        defaultAi;
  }

  protected onAiChanged_(e: CustomEvent<AiChoice>) {
    this.change_({ai: e.detail});
  }

  // The spaces.

  protected getPermissions_(space: AgentSpace): SpacePermissions {
    return getPermissions(this.getProfile_(), space.id);
  }

  protected getSummaryLabel_(space: AgentSpace): string {
    return loadTimeData.getStringF('agentsEditSpace', space.name);
  }

  protected keepsSites_(space: AgentSpace): boolean {
    const permissions = this.getPermissions_(space);
    return !!(permissions.allowed.length + permissions.blocked.length);
  }

  /** Returns the two lines about what the agent can do in `space`. */
  protected getSummary_(space: AgentSpace): SummaryPart[][] {
    const permissions = this.getPermissions_(space);
    if (permissions.access === 'none') {
      return [];
    }
    const show = (sites: string[]) =>
        sites.map(site => this.state!.labels[site] || site);
    const first: SummaryPart[] = [];
    const second: SummaryPart[] = [];
    if (permissions.allowed.length) {
      first.push({
        text: loadTimeData.getStringF(
            'agentsWithoutAsking', shortenList(show(permissions.allowed), 2)),
      });
      second.push({
        text: loadTimeData.getString(
            permissions.asks ? 'agentsOthersAsk' : 'agentsOthersBlocked'),
      });
    } else {
      first.push({
        text: loadTimeData.getString(
            permissions.asks ? 'agentsAsksAlways' : 'agentsNoSites'),
        isWarning: true,
      });
    }
    if (lacksContainer(permissions, space, this.state!.spaces)) {
      second.unshift({
        text: loadTimeData.getString('agentsNeedsContainer'),
        isWarning: true,
      });
    } else if (
        permissions.access === 'act' &&
        getSharingSpaces(space, this.state!.spaces)
            .some(other => this.getPermissions_(other).access === 'none')) {
      second.push({text: loadTimeData.getString('agentsSharedSessions')});
    }
    if (permissions.blocked.length) {
      second.push({
        text: loadTimeData.getStringF(
            'agentsNever', shortenList(show(permissions.blocked), 1)),
      });
    }
    return [first, second];
  }

  protected onAccessChoiceChanged_(e: CustomEvent<string>) {
    const id = (e.currentTarget as HTMLElement).dataset['space']!;
    this.savePermissions_(id, {
      ...getPermissions(this.getProfile_(), id),
      access: e.detail as SpaceAccess,
    });
  }

  protected onSummaryClick_(e: Event) {
    this.editedSpace_ = (e.currentTarget as HTMLElement).dataset['space']!;
    this.dialog_ = 'space';
  }

  protected onPermissionsChanged_(e: CustomEvent<SpacePermissions>) {
    this.savePermissions_(this.editedSpace_, e.detail);
  }

  private savePermissions_(space: string, permissions: SpacePermissions) {
    this.change_(
        {spaces: {...this.getProfile_().spaces, [space]: permissions}});
  }

  // What's for all the spaces.

  protected lacksFiles_(): boolean {
    const profile = this.getProfile_();
    return profile.uploads === 'listed' && !profile.files.length;
  }

  protected getFilesText_(): string {
    const names = this.getProfile_().files.map(
        file => file.split(/[\\/]/).filter(part => part).pop() || file);
    return names.length ? loadTimeData.getStringF(
                              'agentsWithoutAsking', shortenList(names, 2)) :
                          loadTimeData.getString('agentsUploadsMissing');
  }

  protected getUploadsText_(): string {
    return loadTimeData.getString(
        this.getProfile_().uploads === 'ask' ? 'agentsUploadsAsk' :
                                               'agentsUploadsNoneDescription');
  }

  protected onFilesClick_() {
    this.dialog_ = 'files';
  }

  protected onFilesChanged_(e: CustomEvent<string[]>) {
    this.change_({files: e.detail});
  }

  protected onUploadsChoiceChanged_(e: CustomEvent<string>) {
    this.change_({uploads: e.detail as AgentProfile['uploads']});
  }

  protected onDownloadsChoiceChanged_(e: CustomEvent<string>) {
    this.change_({asks_to_download: e.detail === 'ask'});
  }

  protected onFormsChoiceChanged_(e: CustomEvent<string>) {
    this.change_({asks_to_send_forms: e.detail === 'ask'});
  }

  protected onGivenTabsChange_(e: CustomEvent<boolean>) {
    this.change_({takes_tabs: e.detail});
  }

  protected canHaveLessPages_(): boolean {
    return this.getProfile_().max_pages > 1;
  }

  protected canHaveMorePages_(): boolean {
    return this.getProfile_().max_pages < MAX_PAGES;
  }

  protected onLessPagesClick_() {
    this.change_({max_pages: this.getProfile_().max_pages - 1});
  }

  protected onMorePagesClick_() {
    this.change_({max_pages: this.getProfile_().max_pages + 1});
  }

  // The profiles themselves.

  protected onProfileChange_(e: Event) {
    this.selected_ = (e.target as HTMLSelectElement).value;
    this.say_('');
  }

  protected onNewClick_() {
    this.say_('');
    this.dialog_ = 'new';
  }

  protected onProfileCreated_(e: CustomEvent<AgentProfile>) {
    const previous = this.selected_;
    this.save_(e.detail);
    this.selected_ = e.detail.id;
    this.say_(loadTimeData.getString('agentsCreated'), () => {
      AgentsBrowserProxyImpl.getInstance().removeProfile(e.detail.id);
      this.selected_ = previous;
    });
  }

  protected onDuplicateClick_() {
    const names = this.getOtherNames_(/*isNew=*/ true);
    let name = this.getProfile_().name;
    do {
      name = loadTimeData.getStringF('agentsCopyName', name);
    } while (names.includes(name));
    const copy = {...this.getProfile_(), id: crypto.randomUUID(), name};
    this.save_(copy);
    this.selected_ = copy.id;
    this.say_(loadTimeData.getString('agentsDuplicated'));
    this.startToRename_();
  }

  protected onRenameClick_() {
    this.say_('');
    this.startToRename_();
  }

  private startToRename_() {
    this.name_ = this.getProfile_().name;
    this.isRenaming_ = true;
  }

  protected onNameValueChanged_(e: CustomEvent<{value: string}>) {
    this.name_ = e.detail.value;
  }

  protected onNameKeydown_(e: KeyboardEvent) {
    if (e.key === 'Enter' && !e.isComposing) {
      this.rename_();
    } else if (e.key === 'Escape') {
      this.stopRenaming_();
    }
  }

  protected onNameDoneClick_() {
    this.rename_();
  }

  protected onNameCancelClick_() {
    this.stopRenaming_();
  }

  private rename_() {
    const error =
        getNameError(this.name_, this.getOtherNames_(/*isNew=*/ false));
    if (error) {
      this.say_(error, null, /*isError=*/ true);
      return;
    }
    this.change_({name: this.name_.trim()});
    this.stopRenaming_();
  }

  private async stopRenaming_() {
    this.isRenaming_ = false;
    this.say_('');
    await this.updateComplete;
    this.shadowRoot.querySelector<HTMLElement>('#rename')!.focus();
  }

  protected onDeleteClick_() {
    const users = this.getUsers_();
    if (users.length) {
      this.say_(
          loadTimeData.getStringF('agentsInUse', joinNames(users)), null,
          /*isError=*/ true);
      return;
    }
    if (this.profiles_.length < 2) {
      this.say_(
          loadTimeData.getString('agentsLastOne'), null, /*isError=*/ true);
      return;
    }
    const removed = this.getProfile_();
    this.profiles_ =
        this.profiles_.filter(profile => profile.id !== removed.id);
    AgentsBrowserProxyImpl.getInstance().removeProfile(removed.id);
    this.say_(loadTimeData.getStringF('agentsDeleted', removed.name), () => {
      this.save_(removed);
      this.selected_ = removed.id;
    });
  }

  protected onDialogClose_() {
    this.dialog_ = '';
  }

  // Saves and messages.

  private change_(change: Partial<AgentProfile>) {
    this.say_('');
    this.save_({...this.getProfile_(), ...change});
  }

  private async save_(profile: AgentProfile) {
    const isNew = !this.profiles_.some(other => other.id === profile.id);
    this.profiles_ = isNew ?
        [...this.profiles_, profile] :
        this.profiles_.map(
            other => other.id === profile.id ? profile : other);
    if (!await AgentsBrowserProxyImpl.getInstance().saveProfile(profile)) {
      this.profiles_ = this.state!.profiles;
    }
  }

  private say_(
      message: string, undo: (() => void)|null = null,
      isError: boolean = false) {
    this.message_ = message;
    this.undo_ = undo;
    this.isError_ = isError;
  }

  protected onUndoClick_() {
    this.undo_!();
    this.say_(loadTimeData.getString('agentsUndone'));
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-profiles': AgentProfilesElement;
  }
}

customElements.define(AgentProfilesElement.is, AgentProfilesElement);
