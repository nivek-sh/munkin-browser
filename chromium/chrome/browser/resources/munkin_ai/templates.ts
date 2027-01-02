// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {getFaviconForPageURL} from 'chrome://resources/js/icon.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import type {TemplateResult} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {html, nothing} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {emptyAgent, explanation, noProgram, others, profileField, task, taskButtons} from './agent_templates.js';
import type {MunkinAiAppElement} from './app.js';
import {ICONS} from './icons.js';
import {renderMarkdown} from './markdown.js';
import type {Message, Source, Tab} from './types.js';

type Part = TemplateResult|typeof nothing;

// The parts of the page, apart because each of them is only there sometimes.

function s(id: string): string {
  return loadTimeData.getString(id);
}

function favicon(url: string): TemplateResult {
  return html`<span class="favicon"
      style="background-image: ${getFaviconForPageURL(url, false)}"></span>`;
}

function chip(
    text: string, icon: TemplateResult, onRemove: (e: Event) => void,
    tab: number = -1): TemplateResult {
  return html`<span class="chip">${icon}<span class="name">${text}</span>
    <button data-tab="${tab}" title="${s('remove')}"
        aria-label="${loadTimeData.getStringF('removeName', text)}"
        @click="${onRemove}">${ICONS.close}</button></span>`;
}

function agentChoiceNotes(this: MunkinAiAppElement): TemplateResult {
  return html`
    ${this.getChoice_().program === 'antigravity' ?
        html`<div class="hint">${s('taskSummarized')}</div>` : nothing}
    ${this.agents_!.isChanged ? html`
      <div class="hint">${s('taskChanged')}</div>
      <button class="plain" @click="${this.onResetChoiceClick_}">
        ${s('taskReset')}</button>` : nothing}`;
}

export function choice(this: MunkinAiAppElement): Part {
  if (this.menu_ !== 'choice') {
    return nothing;
  }
  const {programs, defaultChoice} = this.state_!;
  const choice = this.getChoice_();
  const isAgent = this.isAgentMode_();
  const models = this.models_ ?? [];
  const model = this.getModel_();
  const effort = choice.effort || model?.defaultEffort || '';
  const isModelKnown = models.some(other => other.id === choice.model);
  const efforts = model?.efforts ?? [];
  return html`<div class="menu choice" role="dialog"
      aria-label="${s(isAgent ? 'taskOptions' : 'options')}"
      @keydown="${this.onMenuKeydown_}">
    ${profileField.call(this)}
    <div role="radiogroup" aria-label="${s('program')}">
      ${programs.map(program => html`<label class="item">
        <input type="radio" name="program" .value="${program.id}"
            .checked="${program.id === choice.program}"
            ?disabled="${!this.isAble_(program.id)}"
            @change="${this.onProgramChange_}">
        <span class="name">${this.isAble_(program.id) ? program.name :
            loadTimeData.getStringF('taskNotYet', program.name)}</span>
        ${!isAgent && program.id === defaultChoice.program ?
            html`<span class="hint">${s('byDefault')}</span>` : nothing}
      </label>`)}
    </div>
    <label class="field"><span>${s('model')}</span>
      <select @change="${this.onModelChange_}" ?disabled="${!this.models_}">
        ${this.models_ ? nothing : html`<option>${s('loading')}</option>`}
        ${models.some(other => !other.id) ? nothing : html`
          <option value="" ?hidden="${!this.models_}"
              .selected="${!!this.models_ && !choice.model}">
            ${s('defaultModel')}</option>`}
        ${isModelKnown || !choice.model || !this.models_ ? nothing : html`
          <option .value="${choice.model}" selected>${choice.model}</option>`}
        ${models.map(other => html`<option .value="${other.id}"
            .selected="${other.id === choice.model}">
          ${this.getOptionText_(other)}</option>`)}
      </select>
    </label>
    ${efforts.length ? html`
      <label class="field"><span>${s('effort')}</span>
        <select @change="${this.onEffortChange_}">
          ${model!.defaultEffort ? nothing : html`
            <option value="" .selected="${!effort}">
              ${s('effortDefault')}</option>`}
          ${efforts.map(other => html`<option .value="${other}"
              .selected="${other === effort}">
            ${this.getEffortName_(other)}</option>`)}
        </select>
      </label>` : nothing}
    ${isAgent ? agentChoiceNotes.call(this) : nothing}
    ${!isAgent && this.isDefaultChoice_() ?
        html`<div class="hint">${s('isDefault')}</div>` : nothing}
    ${!isAgent && !this.isDefaultChoice_() ?
        html`<button class="plain" @click="${this.onUseAlwaysClick_}">
          ${s('useAlways')}</button>` : nothing}
  </div>`;
}

function tabItem(tab: Tab): TemplateResult {
  return html`${favicon(tab.url)}<span class="name">${tab.title}</span>`;
}

export function addMenu(this: MunkinAiAppElement): Part {
  if (this.menu_ !== 'add') {
    return nothing;
  }
  const page = this.state_!.page;
  const isShared = (tab: Tab) => tab.tab === this.getPage_()?.tab ||
      this.sharedTabs_.some(shared => shared.tab === tab.tab);
  const tabs = this.available_.tabs.filter(
      tab => !isShared(tab) && tab.tab !== page?.tab);
  return html`<div class="menu" role="menu" aria-label="${s('add')}"
      @keydown="${this.onMenuKeydown_}">
    ${this.tabToGive_ && !this.tabToGive_.problem && !this.getGivenTab_() ?
        html`
      <button class="item" role="menuitem" @click="${this.onGiveClick_}">
        ${ICONS.agent}<span class="name">${s('taskGiveThis')}</span></button>` :
        nothing}
    ${page && !isShared(page) ? html`
      <button class="item" role="menuitem" @click="${this.onAddPageClick_}">
        ${ICONS.page}<span class="name">${s('addPage')}</span></button>` :
                                nothing}
    ${this.available_.hasSelection && !this.sharesSelection_ ? html`
      <button class="item" role="menuitem"
          @click="${this.onAddSelectionClick_}">
        ${ICONS.text}<span class="name">${s('addSelection')}</span></button>` :
                                                               nothing}
    ${this.sharesTabList_ ? nothing : html`
      <button class="item" role="menuitem" @click="${this.onAddTabListClick_}">
        ${ICONS.list}<span class="name">${s('addTabList')}</span></button>`}
    ${tabs.length ? html`<div class="title">${s('otherTabs')}</div>` : nothing}
    ${tabs.map(tab => html`
      <button class="item" role="menuitem" data-tab="${tab.tab}"
          title="${tab.url}" @click="${this.onAddTabClick_}">
        ${tabItem(tab)}</button>`)}
  </div>`;
}

export function mentionMenu(this: MunkinAiAppElement): Part {
  if (this.menu_ !== 'mention') {
    return nothing;
  }
  return html`<div class="menu" id="mentions" role="listbox"
      aria-label="${s('otherTabs')}">
    ${this.getMentions_().map((tab, i) => html`
      <button class="item" role="option" id="mention-${i}" data-index="${i}"
          tabindex="-1" title="${tab.url}"
          aria-selected="${i === this.menuIndex_}"
          @mousedown="${this.onMentionMousedown_}"
          @click="${this.onMentionClick_}">${tabItem(tab)}</button>`)}
  </div>`;
}

function source(this: MunkinAiAppElement, source: Source): TemplateResult {
  switch (source.type) {
    case 'page':
      return html`<span class="source" title="${source.url!}">
        ${favicon(source.url!)}<span class="name">${source.title}</span>
      </span>`;
    case 'given':
      return html`<span class="source" title="${source.url!}">${ICONS.agent}
        <span class="name">${
          loadTimeData.getStringF('taskGave', source.title!)}</span></span>`;
    case 'picture':
      return html`<img class="picture" alt="${s('picture')}"
          src="data:image/jpeg;base64,${source.picture!}">`;
    case 'selection':
      return html`<span class="source">${ICONS.text}
        <span class="name">${s('selection')}</span></span>`;
    case 'tabs':
      return html`<span class="source">${ICONS.list}
        <span class="name">${this.getTabCountText_(source.count ?? 0)}</span>
      </span>`;
  }
}

function proposal(this: MunkinAiAppElement, message: Message): Part {
  if (!message.proposal) {
    return nothing;
  }
  const {title, actions, applied} = message.proposal;
  const isPending = !!message.isPending;
  const isTicked = (i: number) =>
      isPending ? !this.unticked_.has(i) : !!applied?.includes(i);
  const ticked = isPending ? this.getTickedCount_(message) : 0;
  return html`<div class="card">
    <strong>${title}</strong>
    ${actions.map((action, i) => html`<div class="action">
      <input type="checkbox" id="action-${i}" data-index="${i}"
          .checked="${isTicked(i)}" ?disabled="${!isPending}"
          @change="${this.onActionChange_}">
      <div>
        <label for="action-${i}">${this.getActionText_(action)}</label>
        <details ?open="${action.type === 'open'}">
          <summary>${action.type === 'open' ? nothing :
              this.getTabCountText_(action.items.length)}</summary>
          ${action.items.map(item => html`
            <div class="page" title="${item.url}">${favicon(item.url)}
              <span class="name">${item.title || item.url}</span></div>`)}
        </details>
      </div>
    </div>`)}
    ${isPending ? html`<div class="buttons">
      <button class="primary" ?disabled="${!ticked}"
          @click="${this.onApplyClick_}">
        ${loadTimeData.getStringF('apply', ticked)}</button>
      <button @click="${this.onCancelClick_}">${s('cancel')}</button>
    </div>` : html`<div class="hint">
      ${s(applied?.length ? 'applied' : 'dismissed')}
    </div>`}
  </div>`;
}

function answer(
    this: MunkinAiAppElement, message: Message, index: number): TemplateResult {
  const isLast = index === this.state_!.messages.length - 1;
  const isArriving = isLast && this.state_!.isBusy;
  return html`<div class="answer">
    ${task.call(this, message, isArriving)}
    ${renderMarkdown(message.text)}
    ${isArriving && !message.text && !message.task ? html`
      <div class="thinking" role="status">${s('thinking')}</div>` : nothing}
    ${message.error ? html`<div class="error" role="alert">
      <span class="mark failure" aria-hidden="true">!</span>
      <div>${this.getErrorText_(message)}
        ${this.getErrorHelp_(message) ?
            html`<div class="hint">${this.getErrorHelp_(message)}</div>` :
            nothing}</div>
    </div>` : nothing}
    ${message.task && isLast && !isArriving ?
        taskButtons.call(this, message) : nothing}
    ${message.error && !message.task && isLast && !isArriving ? html`
      <div class="buttons"><button @click="${this.onRetryClick_}">
        ${s('retry')}</button></div>` : nothing}
    ${message.needsTabs && isLast ? html`<div class="card">
      ${s('shareTabsQuestion')}
      <div class="buttons"><button class="primary"
          @click="${this.onShareTabsClick_}">${s('shareTabs')}</button></div>
    </div>` : nothing}
    ${proposal.call(this, message)}
    ${message.text && !isArriving ? html`
      <button class="small" data-index="${index}" title="${s('copy')}"
          aria-label="${s('copy')}" @click="${this.onCopyClick_}">
        ${this.copied_ === index ? ICONS.check : ICONS.copy}</button>` :
                                    nothing}
  </div>`;
}

// What there is before the first question.
function empty(this: MunkinAiAppElement): Part {
  if (!this.state_) {
    return nothing;
  }
  if (this.isAgentMode_() && !this.isTaskLive_()) {
    if (!this.canUseAgents_()) {
      return noProgram.call(this);
    }
    if (!this.agents_!.hasStarted) {
      return explanation.call(this);
    }
  }
  if (this.state_.messages.length) {
    return nothing;
  }
  if (this.isAgentMode_()) {
    return emptyAgent.call(this);
  }
  const canSummarize = !!this.getPage_();
  return html`<div class="empty">
    ${canSummarize ? html`
      <button @click="${this.onSummaryClick_}">${s('suggestSummary')}</button>` :
                     nothing}
    <button @click="${this.onTidyClick_}">${s('suggestTabs')}</button>
    <p class="hint">
      ${loadTimeData.getStringF('warning', this.getProgramName_())}</p>
  </div>`;
}

// Everything that there is in the list, from the top.
export function messages(this: MunkinAiAppElement): TemplateResult {
  const list = this.state_?.messages.map((message, i) => html`${
      message.isAnswer ? answer.call(this, message, i) :
                         question.call(this, message)}`);
  // What explains how it works goes where the person is looking.
  return html`${others.call(this)}${list}${empty.call(this)}`;
}

function question(
    this: MunkinAiAppElement, message: Message): TemplateResult {
  return html`<div class="question">
    <div class="text">${message.text}</div>
    ${message.sources?.length ? html`<div class="sources">${
        message.sources.map(item => source.call(this, item))}</div>` : nothing}
    ${message.agentProfile === undefined ? nothing : html`
      <span class="source">${ICONS.agent}<span class="name">
        ${message.agentProfile ?
            loadTimeData.getStringF('taskByAgent', message.agentProfile) :
            s('taskModeAgent')}</span></span>`}
  </div>`;
}

// What goes with the next question.
export function chips(this: MunkinAiAppElement): TemplateResult {
  const page = this.getPage_();
  const given = this.getGivenTab_();
  return html`<div class="chips">
    ${given ? chip(
                  loadTimeData.getStringF('taskGive', given.title), ICONS.agent,
                  this.onRemoveGivenClick_) :
              nothing}
    ${given?.problem ?
        html`<span class="problem" role="alert">${given.problem}</span>` :
        nothing}
    ${page ? chip(page.title, favicon(page.url), this.onRemovePageClick_) :
             nothing}
    ${this.sharedTabs_.map(
        tab => chip(
            tab.title, favicon(tab.url), this.onRemoveTabClick_, tab.tab))}
    ${this.sharesSelection_ ?
        chip(s('selection'), ICONS.text, this.onRemoveSelectionClick_) :
        nothing}
    ${this.sharesTabList_ ?
        chip(s('tabList'), ICONS.list, this.onRemoveTabListClick_) :
        nothing}
  </div>`;
}
