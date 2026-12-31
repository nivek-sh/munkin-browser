// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import '/strings.m.js';
import './agent_card.js';
import './agent_question.js';
import './agent_steps.js';

import {ColorChangeUpdater} from 'chrome://resources/cr_components/color_change_listener/colors_css_updater.js';
import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {MODE_TEXTS} from './agent_templates.js';
import {getCss} from './app.css.js';
import {getHtml} from './app.html.js';
import type {Question} from './browser_proxy.js';
import {browser} from './browser_proxy.js';
import {isWebUrl} from './markdown.js';
import type {Action, AgentsState, Choice, Message, Model, State, Tab, TabsToShare, TabToGive, Task} from './types.js';

// How far from the end the answers keep scrolling the list, in pixels.
const SCROLL_MARGIN = 40;
const MAX_MENTIONS = 8;
// What's between the cursor and the last @, if it can be the name of a tab.
const MENTION = /(?:^|\s)@([^@\n]{0,40})$/;

export interface MunkinAiAppElement {
  $: {
    list: HTMLElement,
    messages: HTMLElement,
    question: HTMLTextAreaElement,
  };
}

const MunkinAiAppElementBase = WebUiListenerMixinLit(CrLitElement);

export class MunkinAiAppElement extends MunkinAiAppElementBase {
  static get is() {
    return 'munkin-ai-app';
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
      question_: {type: String},
      sharesPage_: {type: Boolean},
      sharesSelection_: {type: Boolean},
      sharesTabList_: {type: Boolean},
      sharedTabs_: {type: Array},
      givenTab_: {type: Object},
      tabToGive_: {type: Object},
      menu_: {type: String},
      menuIndex_: {type: Number},
      mention_: {type: String},
      available_: {type: Object},
      models_: {type: Array},
      unticked_: {type: Object},
      copied_: {type: Number},
      agents_: {type: Object},
      agentSpaces_: {type: Object},
      showsSteps_: {type: Boolean},
      staysAtEnd_: {type: Boolean},
    };
  }

  protected accessor state_: State|null = null;
  protected accessor question_: string = '';

  // What goes with the next question. The page is the one that's showing,
  // until someone takes it out.
  protected accessor sharesPage_: boolean = true;
  protected accessor sharesSelection_: boolean = false;
  protected accessor sharesTabList_: boolean = false;
  protected accessor sharedTabs_: Tab[] = [];
  // The one that the agent uses to do what it's asked for, or that it can't.
  protected accessor givenTab_: TabToGive|null = null;
  // The one that's showing, while there's a menu to choose it.
  protected accessor tabToGive_: TabToGive|null = null;

  protected accessor menu_: 'none'|'add'|'mention'|'choice' = 'none';
  // The tab that Enter chooses in the menu of the mentions.
  protected accessor menuIndex_: number = 0;
  protected accessor mention_: string = '';
  protected accessor available_: TabsToShare = {tabs: [], hasSelection: false};
  // Null while the program tells them.
  protected accessor models_: Model[]|null = null;

  // The actions of the last proposal that won't be done.
  protected accessor unticked_: Set<number> = new Set();
  // The message that has just been copied.
  protected accessor copied_: number = -1;

  // Null if agents can't be used.
  protected accessor agents_: AgentsState|null = null;
  // The spaces where the next question is for an agent.
  protected accessor agentSpaces_: Set<string> = new Set();
  protected accessor showsSteps_: boolean = false;

  protected accessor staysAtEnd_: boolean = true;
  // The one that has told `models_`.
  private modelsProgram_: string = '';

  override connectedCallback() {
    super.connectedCallback();
    // Its start() needs Mojo.
    this.addWebUiListener(
        'colors', () => ColorChangeUpdater.forDocument().refreshColorsCss());
    this.addWebUiListener('state', (state: State) => this.setState_(state));
    this.addWebUiListener('answer', (answer: Message) => {
      if (this.state_?.messages.length) {
        this.state_ = {
          ...this.state_,
          messages: [...this.state_.messages.slice(0, -1), answer],
        };
      }
    });
    this.addWebUiListener('page', (page: Tab|null) => {
      if (this.state_) {
        this.state_ = {...this.state_, page};
      }
    });
    this.addWebUiListener(
        'agents', (agents: AgentsState) => this.setAgents_(agents));
    browser.getState().then(state => this.setState_(state));
    browser.getAgents().then(agents => {
      this.setAgents_(agents);
      this.takeOfferedTab_();
    });
    this.addWebUiListener('tab-offered', () => this.takeOfferedTab_());
    // The column takes the focus when it opens.
    window.addEventListener('focus', () => this.$.question.focus());
    document.addEventListener('pointerdown', e => {
      const path = e.composedPath();
      if (this.menu_ !== 'none' &&
          !path.some(
              element => element instanceof HTMLElement &&
                  (element.classList.contains('menu') ||
                   element.hasAttribute('aria-expanded')))) {
        this.menu_ = 'none';
      }
    });
    // Whatever has the focus.
    document.addEventListener('keydown', e => {
      if (e.key === 'Escape' && !e.defaultPrevented && this.menu_ !== 'none') {
        e.preventDefault();
        this.closeMenu_();
      }
    });
  }

  override firstUpdated() {
    this.$.question.focus();
    // Some parts of it change on their own.
    new ResizeObserver(() => this.scrollToEnd_()).observe(this.$.list);
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    const question = this.$.question;
    question.style.height = 'auto';
    question.style.height = `${question.scrollHeight}px`;
    this.scrollToEnd_();
  }

  private scrollToEnd_() {
    if (this.staysAtEnd_) {
      this.$.messages.scrollTop = this.$.messages.scrollHeight;
    }
  }

  private setAgents_(agents: AgentsState) {
    // It's empty if they can't be used.
    this.agents_ = agents.space ? agents : null;
    this.updateModels_();
  }

  private setState_(state: State) {
    if (!state.choice) {
      // The window is closing.
      return;
    }
    const last = this.state_;
    this.state_ = state;
    this.style.setProperty('--roundness', `${state.roundness}`);
    if (last && last.space !== state.space) {
      this.resetAttachments_();
      this.sharesPage_ = true;
      this.menu_ = 'none';
      this.showsSteps_ = false;
      this.staysAtEnd_ = true;
    }
    const answer = state.messages.at(-1);
    if (answer?.isPending &&
        !(last?.space === state.space && last.messages.at(-1)?.isPending)) {
      this.unticked_ = new Set(
          answer.proposal!.actions.flatMap((action, i) => {
            return action.type === 'close' ? [i] : [];
          }));
    }
    this.updateModels_();
  }

  // ---- The program, its model and its effort ----

  // What the next question is for.
  protected getChoice_(): Choice {
    return this.isAgentMode_() ? this.agents_!.choice : this.state_!.choice;
  }

  protected getProgramName_(): string {
    const id = this.state_ && this.getChoice_().program;
    return this.state_?.programs.find(program => program.id === id)?.name ?? '';
  }

  protected getModel_(): Model|undefined {
    return this.models_?.find(model => model.id === this.getChoice_().model);
  }

  // The one of the program is also in the list with its own name.
  protected getOptionText_({id, name}: Model): string {
    if (!name) {
      return loadTimeData.getString('defaultModel');
    }
    return id ? name : `${name} (${loadTimeData.getString('byDefault')})`;
  }

  // The model and the effort, without those that the program decides.
  protected getModelText_(): string {
    const {model, effort} = this.getChoice_();
    return [
      model && (this.getModel_()?.name || model),
      effort && this.getEffortName_(effort),
    ].filter(text => text).join(' · ');
  }

  protected getEffortName_(effort: string): string {
    const name = `effort-${effort}`;
    return loadTimeData.valueExists(name) ?
        loadTimeData.getString(name) :
        effort.charAt(0).toUpperCase() + effort.slice(1);
  }

  protected isDefaultChoice_(): boolean {
    const {choice, defaultChoice} = this.state_!;
    return choice.program === defaultChoice.program &&
        choice.model === defaultChoice.model &&
        choice.effort === defaultChoice.effort;
  }

  // Gets the ones of the program, if there's a menu that shows them.
  private updateModels_() {
    if (!this.state_ || this.getChoice_().program === this.modelsProgram_) {
      return;
    }
    this.models_ = null;
    this.modelsProgram_ = '';
    if (this.menu_ !== 'choice') {
      return;
    }
    const {program} = this.getChoice_();
    this.modelsProgram_ = program;
    browser.getModels(program).then(models => {
      if (program === this.modelsProgram_) {
        this.models_ = models;
      }
    });
  }

  private setChoice_(choice: Choice, isDefault: boolean = false) {
    if (this.isAgentMode_()) {
      browser.setAgentChoice(choice);
    } else {
      browser.setChoice(choice, isDefault);
    }
  }

  protected onChoiceClick_() {
    this.menu_ = this.menu_ === 'choice' ? 'none' : 'choice';
    // They may have changed since the last time.
    this.modelsProgram_ = '';
    this.updateModels_();
  }

  protected onProgramChange_(e: Event) {
    const program = (e.currentTarget as HTMLInputElement).value;
    // The one that's used by default has its model too.
    const {defaultChoice} = this.state_!;
    this.setChoice_(
        program === defaultChoice.program ? defaultChoice :
                                            {program, model: '', effort: ''});
  }

  protected onModelChange_(e: Event) {
    const id = (e.currentTarget as HTMLSelectElement).value;
    const model = this.models_?.find(model => model.id === id);
    const {program, effort} = this.getChoice_();
    this.setChoice_({
      program,
      model: id,
      effort: model?.efforts.includes(effort) ? effort :
                                                model?.defaultEffort ?? '',
    });
  }

  protected onEffortChange_(e: Event) {
    const effort = (e.currentTarget as HTMLSelectElement).value;
    this.setChoice_({...this.getChoice_(), effort});
  }

  protected onUseAlwaysClick_() {
    this.setChoice_(this.state_!.choice, /*isDefault=*/ true);
  }

  // ---- What lets it use the browser ----

  // Whether it's doing something on the web for this conversation.
  protected isTaskLive_(): boolean {
    return !!this.state_?.isBusy && !!this.getLastTask_();
  }

  protected getLastTask_(): Task|null {
    return this.state_?.messages.at(-1)?.task ?? null;
  }

  protected isAgentMode_(): boolean {
    return !!this.agents_ && !!this.state_ &&
        (this.isTaskLive_() || this.agentSpaces_.has(this.state_.space));
  }

  private setAgentMode_(isAgent: boolean) {
    const spaces = new Set(this.agentSpaces_);
    if (isAgent) {
      spaces.add(this.state_!.space);
    } else {
      spaces.delete(this.state_!.space);
    }
    this.agentSpaces_ = spaces;
    this.menu_ = 'none';
    // What explains it, or the question that was there.
    this.staysAtEnd_ = true;
  }

  // Whether there's some program that can do it.
  protected canUseAgents_(): boolean {
    return !!this.agents_?.programs.length;
  }

  protected isAble_(program: string): boolean {
    return !this.isAgentMode_() || this.agents_!.programs.includes(program);
  }

  protected canWrite_(): boolean {
    return !this.isAgentMode_() || this.isTaskLive_() ||
        (this.agents_!.hasStarted && this.canUseAgents_());
  }

  protected getProfileName_(): string {
    const {profile, profiles} = this.agents_!;
    return profile ? profiles.find(({id}) => id === profile)?.name ?? '' :
                     loadTimeData.getString('taskOnlySpaceShort');
  }

  protected getHeader_(): string {
    return this.isAgentMode_() ? this.getProfileName_() :
                                 this.getProgramName_();
  }

  protected getHeaderHint_(): string {
    return this.isAgentMode_() ?
        [
          this.agents_!.mode === 'supervised' ?
              '' :
              loadTimeData.getString(MODE_TEXTS[this.agents_!.mode]),
          this.getProgramName_(),
          this.getModelText_(),
        ]
            .filter(text => text)
            .join(' · ') :
        this.getModelText_();
  }

  protected getOptionsHelp_(): string {
    return loadTimeData.getString(
        this.isAgentMode_() ? 'taskOptions' : 'options');
  }

  protected getPlaceholder_(): string {
    return loadTimeData.getString(
        this.isAgentMode_() ? 'taskPlaceholder' : 'placeholder');
  }

  protected getSendHelp_(): string {
    return loadTimeData.getStringF('taskSendHelp', this.getProfileName_());
  }

  protected onModeClick_(e: Event) {
    this.setAgentMode_((e.currentTarget as HTMLElement).id === 'agentMode');
    this.updateModels_();
  }

  protected async onModeKeydown_(e: KeyboardEvent) {
    if (e.key.startsWith('Arrow')) {
      e.preventDefault();
      this.setAgentMode_(!this.isAgentMode_());
      await this.updateComplete;
      this.shadowRoot.querySelector<HTMLElement>('[role=radio][tabindex="0"]')
          ?.focus();
    }
  }

  protected onProfileChange_(e: Event) {
    browser.setAgentProfile((e.currentTarget as HTMLSelectElement).value);
  }

  protected onSupervisionChange_(e: Event) {
    browser.setAgentMode((e.currentTarget as HTMLSelectElement).value);
  }

  protected onResetChoiceClick_() {
    browser.setAgentChoice(null);
  }

  protected onAgentSettingsClick_() {
    this.menu_ = 'none';
    browser.openAgentSettings();
  }

  protected async onStartClick_() {
    browser.startAgents();
    this.agents_ = {...this.agents_!, hasStarted: true};
    await this.updateComplete;
    this.$.question.focus();
  }

  protected onSuggestionClick_(e: Event) {
    this.question_ = (e.currentTarget as HTMLElement).textContent.trim();
    this.$.question.focus();
  }

  protected onOtherClick_(e: Event) {
    browser.goToSpace((e.currentTarget as HTMLElement).dataset['space']!);
  }

  protected onRunClick_(e: Event) {
    browser.openRun((e.currentTarget as HTMLElement).dataset['run']!);
  }

  protected onSeeSteps_() {
    this.showsSteps_ = true;
  }

  protected onStepsClose_() {
    this.showsSteps_ = false;
    this.$.question.focus();
  }

  protected onSeeAgentsClick_() {
    browser.seeAgents();
  }

  protected onTurnOnClick_() {
    browser.startAgents();
    this.askAgain_(/*sharesTabList=*/ false);
  }

  protected onOtherChoiceClick_() {
    this.setAgentMode_(true);
    this.onChoiceClick_();
  }

  // Whether it asks something that is further down.
  protected isQuestionHidden_(): boolean {
    return this.isTaskLive_() && !!this.agents_?.live?.question &&
        !this.staysAtEnd_;
  }

  protected onJumpClick_() {
    this.staysAtEnd_ = true;
    this.scrollToEnd_();
  }

  // ---- What goes with the question ----

  // The page, unless it's one of the browser or someone has taken it out.
  protected getPage_(): Tab|null {
    const page = this.state_?.page ?? null;
    // It's more than seeing it.
    return this.sharesPage_ && page && this.getGivenTab_()?.tab !== page.tab &&
            !this.sharedTabs_.some(tab => tab.tab === page.tab) ?
        page :
        null;
  }

  // Someone has chosen to give a tab in its menu.
  private async takeOfferedTab_() {
    const tab = this.agents_ ? await browser.getTabToGive(true) : null;
    if (tab) {
      this.setAgentMode_(true);
      this.givenTab_ = tab;
      this.updateModels_();
      this.$.question.focus();
    }
  }

  // It isn't for the questions that nobody does anything for.
  protected getGivenTab_(): TabToGive|null {
    return this.isAgentMode_() && !this.isTaskLive_() ? this.givenTab_ : null;
  }

  protected onGiveClick_() {
    this.givenTab_ = this.tabToGive_;
    this.closeMenu_();
  }

  protected onRemoveGivenClick_() {
    this.givenTab_ = null;
    this.$.question.focus();
  }

  private resetAttachments_() {
    this.givenTab_ = null;
    this.sharedTabs_ = [];
    this.sharesSelection_ = false;
    this.sharesTabList_ = false;
  }

  protected onRemovePageClick_() {
    this.sharesPage_ = false;
  }

  protected onRemoveSelectionClick_() {
    this.sharesSelection_ = false;
  }

  protected onRemoveTabListClick_() {
    this.sharesTabList_ = false;
  }

  protected onRemoveTabClick_(e: Event) {
    const id = Number((e.currentTarget as HTMLElement).dataset['tab']);
    this.sharedTabs_ = this.sharedTabs_.filter(tab => tab.tab !== id);
  }

  protected async onAddClick_() {
    if (this.menu_ === 'add') {
      this.menu_ = 'none';
      return;
    }
    const [available, tabToGive] = await Promise.all([
      browser.getTabs(),
      this.isAgentMode_() ? browser.getTabToGive(false) : null,
    ]);
    this.available_ = available;
    this.tabToGive_ = tabToGive;
    this.menu_ = 'add';
    await this.updateComplete;
    this.shadowRoot.querySelector<HTMLElement>('.menu button')?.focus();
  }

  protected onAddPageClick_() {
    this.sharesPage_ = true;
    this.closeMenu_();
  }

  protected onAddSelectionClick_() {
    this.sharesSelection_ = true;
    this.closeMenu_();
  }

  protected onAddTabListClick_() {
    this.sharesTabList_ = true;
    this.closeMenu_();
  }

  protected onAddTabClick_(e: Event) {
    const id = Number((e.currentTarget as HTMLElement).dataset['tab']);
    const tab = this.available_.tabs.find(tab => tab.tab === id);
    if (tab) {
      this.addTab_(tab);
    }
    this.closeMenu_();
  }

  private addTab_(tab: Tab) {
    if (tab.tab === this.state_!.page?.tab) {
      this.sharesPage_ = true;
    } else if (!this.sharedTabs_.some(shared => shared.tab === tab.tab)) {
      this.sharedTabs_ = [...this.sharedTabs_, tab];
    }
  }

  private closeMenu_() {
    this.menu_ = 'none';
    this.$.question.focus();
  }

  protected onMenuKeydown_(e: KeyboardEvent) {
    const step = {ArrowDown: 1, ArrowUp: -1}[e.key];
    if (step && this.menu_ === 'add') {
      e.preventDefault();
      const items = [
        ...this.shadowRoot.querySelectorAll<HTMLElement>('.menu button'),
      ];
      const index = items.indexOf(this.shadowRoot.activeElement as HTMLElement);
      items.at((index + step + items.length) % items.length)?.focus();
    }
  }

  // ---- The tabs that are mentioned with @ ----

  protected getMentions_(): Tab[] {
    const text = this.mention_.toLocaleLowerCase();
    return this.available_.tabs
        .filter(
            tab => tab.title.toLocaleLowerCase().includes(text) ||
                new URL(tab.url).host.includes(text))
        .slice(0, MAX_MENTIONS);
  }

  private async updateMention_() {
    const question = this.$.question;
    const match =
        MENTION.exec(question.value.slice(0, question.selectionStart));
    if (!match) {
      if (this.menu_ === 'mention') {
        this.menu_ = 'none';
      }
      return;
    }
    this.mention_ = match[1]!;
    this.menuIndex_ = 0;
    if (this.menu_ !== 'mention') {
      this.available_ = await browser.getTabs();
      this.menu_ = 'mention';
    }
    if (!this.getMentions_().length) {
      this.menu_ = 'none';
    }
  }

  protected getActiveMention_(): string {
    return this.menu_ === 'mention' ? `mention-${this.menuIndex_}` : '';
  }

  protected onMentionClick_(e: Event) {
    this.choose_(Number((e.currentTarget as HTMLElement).dataset['index']));
  }

  // So that the text field keeps the focus.
  protected onMentionMousedown_(e: Event) {
    e.preventDefault();
  }

  private choose_(index: number) {
    const tab = this.getMentions_()[index];
    if (!tab) {
      return;
    }
    this.addTab_(tab);
    const question = this.$.question;
    const end = question.selectionStart;
    const start = end - this.mention_.length - 1;
    question.setRangeText(`${tab.title} `, start, end, 'end');
    this.question_ = question.value;
    this.closeMenu_();
  }

  // ---- The question ----

  protected canSend_(): boolean {
    return !!this.state_ && !this.state_.isBusy && this.canWrite_() &&
        !this.getGivenTab_()?.problem && !!this.question_.trim();
  }

  protected onQuestionInput_() {
    this.question_ = this.$.question.value;
    this.updateMention_();
  }

  protected onQuestionKeydown_(e: KeyboardEvent) {
    if (e.isComposing) {
      return;
    }
    if (this.menu_ === 'mention') {
      const count = this.getMentions_().length;
      const step = {ArrowDown: 1, ArrowUp: -1}[e.key];
      if (step) {
        this.menuIndex_ = (this.menuIndex_ + step + count) % count;
      } else if (e.key === 'Enter' || e.key === 'Tab') {
        this.choose_(this.menuIndex_);
      } else if (e.key === 'Escape') {
        this.menu_ = 'none';
      } else {
        return;
      }
      e.preventDefault();
    } else if (e.key === 'Enter' && !e.shiftKey) {
      e.preventDefault();
      this.onSendClick_();
    }
  }

  protected onSendClick_() {
    if (!this.canSend_()) {
      return;
    }
    this.ask_({
      text: this.question_.trim(),
      tabs: this.getTabsToAsk_(),
      selection: this.sharesSelection_,
      tabList: this.sharesTabList_,
      give: this.getGivenTab_()?.tab,
      task: this.getTask_(),
    });
    this.question_ = '';
    this.resetAttachments_();
  }

  // Nothing if it only has to answer.
  private getTask_(): Question['task'] {
    if (!this.isAgentMode_()) {
      return undefined;
    }
    const {profile, mode, choice} = this.agents_!;
    return {profile, mode, ...choice};
  }

  private getTabsToAsk_(): number[] {
    const page = this.getPage_();
    return [...(page ? [page] : []), ...this.sharedTabs_]
        .map(tab => tab.tab)
        .filter(tab => tab !== this.getGivenTab_()?.tab);
  }

  private ask_(question: Question) {
    this.staysAtEnd_ = true;
    this.menu_ = 'none';
    this.showsSteps_ = false;
    browser.ask(question);
  }

  protected onSummaryClick_() {
    this.ask_({
      text: loadTimeData.getString('suggestSummary'),
      tabs: this.getTabsToAsk_(),
    });
  }

  protected onTidyClick_() {
    this.ask_({text: loadTimeData.getString('suggestTabs'), tabList: true});
  }

  // The AI has asked to see which tabs are open.
  protected onShareTabsClick_() {
    this.askAgain_(/*sharesTabList=*/ true);
  }

  protected onRetryClick_() {
    this.askAgain_(/*sharesTabList=*/ false);
  }

  // Asks the last question with what it had, and maybe with the list of tabs.
  private askAgain_(sharesTabList: boolean) {
    const question = this.state_!.messages.at(-2);
    if (question) {
      this.setAgentMode_(question.agentProfile !== undefined);
      const sources = question.sources ?? [];
      this.ask_({
        text: question.text,
        tabs: sources.flatMap(
            ({type, tab}) =>
                tab === undefined || type === 'given' ? [] : [tab]),
        give: sources.find(({type}) => type === 'given')?.tab,
        selection: sources.some(({type}) => type === 'selection'),
        tabList: sharesTabList || sources.some(({type}) => type === 'tabs'),
        isRetry: true,
        task: this.getTask_(),
      });
    }
  }

  protected onStopClick_() {
    browser.stop();
    this.$.question.focus();
  }

  protected onClearClick_() {
    browser.clear();
    this.setAgentMode_(false);
    this.showsSteps_ = false;
    this.resetAttachments_();
    this.sharesPage_ = true;
    this.$.question.focus();
  }

  protected onCloseClick_() {
    browser.close();
  }

  // ---- The messages ----

  protected onMessagesScroll_() {
    const {scrollTop, scrollHeight, clientHeight} = this.$.messages;
    this.staysAtEnd_ = scrollTop + clientHeight > scrollHeight - SCROLL_MARGIN;
  }

  protected onMessagesClick_(e: MouseEvent) {
    this.openLink_(e);
  }

  protected onMessagesAuxclick_(e: MouseEvent) {
    this.openLink_(e);
  }

  // The links open in a tab, because this isn't one.
  private openLink_(e: MouseEvent) {
    const link = e.composedPath().find(
        element => element instanceof HTMLAnchorElement);
    if (link && (e.button === 0 || e.button === 1)) {
      e.preventDefault();
      if (isWebUrl(link.href)) {
        browser.openLink(link.href);
      }
    }
  }

  protected async onCopyClick_(e: Event) {
    const index = Number((e.currentTarget as HTMLElement).dataset['index']);
    await navigator.clipboard.writeText(this.state_!.messages[index]!.text);
    this.copied_ = index;
    setTimeout(() => this.copied_ = -1, 1500);
  }

  protected getErrorText_(message: Message): string {
    if (message.error === 'too_many_agents' && this.agents_) {
      return this.agents_.limit;
    }
    const id = {
      agents_off: 'taskOff',
      closed: 'errorClosed',
      empty: 'errorEmpty',
      missing: 'errorMissing',
      no_profile: 'taskNoProfile',
      not_isolated: message.task ? 'taskNotIsolated' : 'errorNotIsolated',
      proposal: 'errorProposal',
    }[message.error!] ??
        'errorFailed';
    return loadTimeData.getStringF(
        id, message.task?.program ?? this.getProgramName_());
  }

  protected getErrorHelp_(message: Message): string {
    switch (message.error) {
      case 'agents_off':
        return loadTimeData.getString('taskOffHelp');
      case 'too_many_agents':
        return loadTimeData.getString('taskLimitHelp');
      default:
        return message.errorDetail ?? '';
    }
  }

  // ---- What the AI proposes ----

  protected getActionText_(action: Action): string {
    switch (action.type) {
      case 'group':
        return action.name ? loadTimeData.getStringF('group', action.name) :
                             loadTimeData.getString('groupUnnamed');
      case 'move':
        return loadTimeData.getStringF('moveTo', action.name);
      case 'archive':
        return loadTimeData.getString('archiveTabs');
      case 'close':
        return loadTimeData.getString('closeTabs');
      case 'open':
        return loadTimeData.getString('openPages');
      case 'bookmark':
        return action.name ?
            loadTimeData.getStringF('bookmarkIn', action.name) :
            loadTimeData.getString('bookmark');
    }
  }

  protected getTabCountText_(count: number): string {
    return count === 1 ? loadTimeData.getString('oneTab') :
                         loadTimeData.getStringF('tabCount', count);
  }

  protected getTickedCount_(message: Message): number {
    return message.proposal!.actions.length - this.unticked_.size;
  }

  protected onActionChange_(e: Event) {
    const input = e.currentTarget as HTMLInputElement;
    const index = Number(input.dataset['index']);
    const unticked = new Set(this.unticked_);
    if (input.checked) {
      unticked.delete(index);
    } else {
      unticked.add(index);
    }
    this.unticked_ = unticked;
  }

  protected onApplyClick_() {
    const actions = this.state_!.messages.at(-1)!.proposal!.actions;
    browser.apply(
        [...actions.keys()].filter(index => !this.unticked_.has(index)));
  }

  protected onCancelClick_() {
    browser.apply([]);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'munkin-ai-app': MunkinAiAppElement;
  }
}

customElements.define(MunkinAiAppElement.is, MunkinAiAppElement);
