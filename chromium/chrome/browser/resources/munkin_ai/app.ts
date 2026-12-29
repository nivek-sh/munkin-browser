// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import '/strings.m.js';

import {ColorChangeUpdater} from 'chrome://resources/cr_components/color_change_listener/colors_css_updater.js';
import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getCss} from './app.css.js';
import {getHtml} from './app.html.js';
import type {Question} from './browser_proxy.js';
import {browser} from './browser_proxy.js';
import {isWebUrl} from './markdown.js';
import type {Action, Choice, Message, Model, State, Tab, TabsToShare} from './types.js';

// How far from the end the answers keep scrolling the list, in pixels.
const SCROLL_MARGIN = 40;
const MAX_MENTIONS = 8;
// What's between the cursor and the last @, if it can be the name of a tab.
const MENTION = /(?:^|\s)@([^@\n]{0,40})$/;

export interface MunkinAiAppElement {
  $: {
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
      menu_: {type: String},
      menuIndex_: {type: Number},
      mention_: {type: String},
      available_: {type: Object},
      models_: {type: Array},
      unticked_: {type: Object},
      copied_: {type: Number},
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

  private staysAtEnd_: boolean = true;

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
    browser.getState().then(state => this.setState_(state));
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
  }

  override firstUpdated() {
    this.$.question.focus();
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    const question = this.$.question;
    question.style.height = 'auto';
    question.style.height = `${question.scrollHeight}px`;
    if (this.staysAtEnd_) {
      this.$.messages.scrollTop = this.$.messages.scrollHeight;
    }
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
    if (last &&
        JSON.stringify(last.choice) !== JSON.stringify(state.choice)) {
      const isSameProgram = last.choice.program === state.choice.program;
      this.updateModels_(!isSameProgram);
    }
  }

  // ---- The program, its model and its effort ----

  protected getProgramName_(): string {
    const id = this.state_?.choice.program;
    return this.state_?.programs.find(program => program.id === id)?.name ?? '';
  }

  protected getModel_(): Model|undefined {
    return this.models_?.find(model => model.id === this.state_!.choice.model);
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
    const {model, effort} = this.state_!.choice;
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

  private updateModels_(forget: boolean) {
    if (forget) {
      this.models_ = null;
    }
    if (this.menu_ !== 'choice') {
      return;
    }
    const choice = this.state_!.choice;
    browser.getModels(choice).then(models => {
      if (choice.program === this.state_!.choice.program) {
        this.models_ = models;
      }
    });
  }

  private setChoice_(choice: Choice, isDefault: boolean = false) {
    browser.setChoice(choice, isDefault);
  }

  protected onChoiceClick_() {
    this.menu_ = this.menu_ === 'choice' ? 'none' : 'choice';
    this.updateModels_(/*forget=*/ false);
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
    const {program, effort} = this.state_!.choice;
    this.setChoice_({
      program,
      model: id,
      effort: model?.efforts.includes(effort) ? effort :
                                                model?.defaultEffort ?? '',
    });
  }

  protected onEffortChange_(e: Event) {
    const effort = (e.currentTarget as HTMLSelectElement).value;
    this.setChoice_({...this.state_!.choice, effort});
  }

  protected onUseAlwaysClick_() {
    this.setChoice_(this.state_!.choice, /*isDefault=*/ true);
  }

  // ---- What goes with the question ----

  // The page, unless it's one of the browser or someone has taken it out.
  protected getPage_(): Tab|null {
    const page = this.state_?.page ?? null;
    return this.sharesPage_ && page &&
            !this.sharedTabs_.some(tab => tab.tab === page.tab) ?
        page :
        null;
  }

  private resetAttachments_() {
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
    this.available_ = await browser.getTabs();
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
    if (e.key === 'Escape') {
      e.preventDefault();
      this.closeMenu_();
      return;
    }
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
    return !!this.state_ && !this.state_.isBusy && !!this.question_.trim();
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
    });
    this.question_ = '';
    this.resetAttachments_();
  }

  private getTabsToAsk_(): number[] {
    const page = this.getPage_();
    return [...(page ? [page] : []), ...this.sharedTabs_].map(tab => tab.tab);
  }

  private ask_(question: Question) {
    this.staysAtEnd_ = true;
    this.menu_ = 'none';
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
      const sources = question.sources ?? [];
      this.ask_({
        text: question.text,
        tabs: sources.flatMap(({tab}) => tab === undefined ? [] : [tab]),
        selection: sources.some(({type}) => type === 'selection'),
        tabList: sharesTabList || sources.some(({type}) => type === 'tabs'),
        isRetry: true,
      });
    }
  }

  protected onStopClick_() {
    browser.stop();
    this.$.question.focus();
  }

  protected onClearClick_() {
    browser.clear();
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
    const id = {
      closed: 'errorClosed',
      empty: 'errorEmpty',
      missing: 'errorMissing',
      not_isolated: 'errorNotIsolated',
      proposal: 'errorProposal',
    }[message.error!] ??
        'errorFailed';
    return loadTimeData.getStringF(id, this.getProgramName_());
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
