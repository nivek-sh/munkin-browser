// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import type {TemplateResult} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {html, nothing} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {MunkinAiAppElement} from './app.js';
import {describeDuration} from './duration.js';
import {ICONS} from './icons.js';
import type {Message, Mode, Task} from './types.js';

type Part = TemplateResult|typeof nothing;

// The names of the modes. The ones of what they do end in "Help".
export const MODE_TEXTS: Record<Mode, string> = {
  'supervised': 'supervisionSupervised',
  'browse': 'supervisionBrowse',
  'auto': 'supervisionAuto',
  'full-access': 'supervisionFull',
};

// The parts of the page that are only there when the AI uses the browser.

function s(id: string): string {
  return loadTimeData.getString(id);
}

// To only ask, or to let it use the browser.
export function modes(this: MunkinAiAppElement): Part {
  if (!this.agents_) {
    return nothing;
  }
  const isAgent = this.isAgentMode_();
  const mode = (id: string, isChosen: boolean, name: string, help: string) =>
      html`<button id="${id}" role="radio" aria-checked="${isChosen}"
          tabindex="${isChosen ? 0 : -1}" title="${s(help)}"
          ?disabled="${this.isTaskLive_()}"
          @click="${this.onModeClick_}">${s(name)}</button>`;
  return html`<div class="segments" role="radiogroup"
      aria-label="${s('taskMode')}" @keydown="${this.onModeKeydown_}">
    ${mode('askMode', !isAgent, 'taskModeAsk', 'taskModeAskHelp')}
    ${mode('agentMode', isAgent, 'taskModeAgent', 'taskModeAgentHelp')}
  </div>`;
}

// The agent profile, on top of what runs it.
export function profileField(this: MunkinAiAppElement): Part {
  if (!this.isAgentMode_()) {
    return nothing;
  }
  const {profiles, profile, mode} = this.agents_!;
  return html`<label class="field"><span>${s('taskProfile')}</span>
      <select id="profile" @change="${this.onProfileChange_}">
        ${profiles.map(other => html`<option .value="${other.id}"
            .selected="${other.id === profile}">${other.name}</option>`)}
      </select>
    </label>
    <div class="hint">
      ${profiles.find(other => other.id === profile)?.hint}</div>
    <button class="plain" @click="${this.onAgentSettingsClick_}">
      ${s('taskProfiles')}</button>
    <label class="field"><span>${s('supervision')}</span>
      <select id="supervision" aria-describedby="supervisionHelp"
          @change="${this.onSupervisionChange_}">
        ${Object.entries(MODE_TEXTS).map(([id, name]) => html`
          <option .value="${id}" .selected="${id === mode}">${s(name)}
          </option>`)}
      </select>
    </label>
    <div class="hint" id="supervisionHelp">
      ${s(`${MODE_TEXTS[mode]}Help`)}</div>
    <hr>`;
}

export function explanation(this: MunkinAiAppElement): TemplateResult {
  const name = this.getProgramName_();
  const {spaceName} = this.agents_!;
  return html`<div class="card explanation">
    <h3>${s('taskFirstTitle')}</h3>
    <p>${loadTimeData.getStringF('taskFirstBody', name)}</p>
    <ul>
      <li>${loadTimeData.getStringF('taskFirstSpace', spaceName)}</li>
      <li>${s('taskFirstAsks')}</li>
      <li>${s('taskFirstNot')}</li>
    </ul>
    <div class="buttons">
      <button id="start" class="primary" @click="${this.onStartClick_}">
        ${s('taskFirstStart')}</button>
      <button @click="${this.onAgentSettingsClick_}">
        ${s('taskFirstSites')}</button>
    </div>
    <div class="hint">
      ${loadTimeData.getStringF('taskFirstAccount', name)}</div>
  </div>`;
}

export function noProgram(this: MunkinAiAppElement): TemplateResult {
  return html`<div class="error" role="alert">
    <span class="mark failure" aria-hidden="true">!</span>
    <div>
      ${loadTimeData.getStringF('taskNoProgram', this.getProgramName_())}
      <div class="hint">${s('taskNoProgramHelp')}</div>
    </div>
  </div>`;
}

export function emptyAgent(this: MunkinAiAppElement): TemplateResult {
  return html`<div class="empty">
    ${this.getPage_() ? html`
      <button @click="${this.onSuggestionClick_}">${s('taskSuggestPrice')}
      </button>
      <button @click="${this.onSuggestionClick_}">${s('taskSuggestOpinions')}
      </button>` : nothing}
    <p class="hint">
      ${loadTimeData.getStringF(
          'taskNote', this.getProfileName_(), this.getProgramName_())}</p>
  </div>`;
}

// The agents that work in other spaces.
export function others(this: MunkinAiAppElement): Part {
  if (!this.agents_) {
    return nothing;
  }
  return html`${this.agents_.others.map(other => html`
    <button class="brief other" data-space="${other.space}"
        @click="${this.onOtherClick_}">
      ${other.asks ?
          html`<span class="mark asks" aria-hidden="true">?</span>` :
          html`<span class="dot"></span>`}
      <div class="name">${other.text}</div>
      <span class="go">${s('taskGo')}${ICONS.right}</span>
    </button>`)}`;
}

function getTitle({state, start, end}: Task): string {
  switch (state) {
    case 'done': {
      const time = start && end ? describeDuration(end - start) : '';
      return time ? loadTimeData.getStringF('taskDoneIn', time) :
                    s('taskDone');
    }
    case 'stopped':
      return s('taskStopped');
    default:
      return s('taskUnfinished');
  }
}

function endedTask(this: MunkinAiAppElement, task: Task): Part {
  const {state, summary, run} = task;
  // What it has said is enough if it didn't do anything.
  if (!summary && state !== 'stopped') {
    return nothing;
  }
  const kind = {done: 'done', stopped: '', failed: 'failure', working: ''};
  const symbol = {done: '✓', stopped: '■', failed: '!', working: ''};
  const details = [
    summary,
    summary && state === 'stopped' ? s('taskPagesClosed') : '',
  ].filter(text => text).join(' · ');
  const content = html`
    <span class="mark ${kind[state]}" aria-hidden="true">${symbol[state]}</span>
    <div><strong>${getTitle(task)}</strong>
      ${details ? html`<div class="hint">${details}</div>` : nothing}</div>`;
  return run ? html`<button class="brief" data-run="${run}"
      title="${s('taskOpenRun')}" @click="${this.onRunClick_}">${content}
      <span class="go">${s('taskDetails')}${ICONS.right}</span>
    </button>` :
               html`<div class="brief">${content}</div>`;
}

// What the AI does, or has done, for an answer.
export function task(
    this: MunkinAiAppElement, {task}: Message, isArriving: boolean): Part {
  if (!task) {
    return nothing;
  }
  if (!isArriving) {
    return endedTask.call(this, task);
  }
  const live = this.agents_?.live ?? null;
  return html`
    <munkin-ai-agent-card .task="${task}" .live="${live}"
        @see-steps="${this.onSeeSteps_}"></munkin-ai-agent-card>
    ${live?.question ? html`
      <munkin-ai-agent-question .question="${live.question}"
          .program="${task.program}"></munkin-ai-agent-question>` : nothing}`;
}

// How to go on after a task that hasn't ended well. There's one way to fix each
// problem.
export function taskButtons(this: MunkinAiAppElement, message: Message): Part {
  const button = (name: string, onClick: () => void) =>
      html`<button @click="${onClick}">${s(name)}</button>`;
  switch (message.error) {
    case undefined:
      return message.task?.state === 'done' ? nothing : html`
        <div class="buttons">${button('taskAgain', this.onRetryClick_)}</div>`;
    case 'agents_off':
      return html`<div class="buttons">
        ${button('taskTurnOn', this.onTurnOnClick_)}</div>`;
    case 'missing':
    case 'not_isolated':
      return html`<div class="buttons">
        ${button('taskOtherProvider', this.onOtherChoiceClick_)}</div>`;
    case 'no_profile':
      return html`<div class="buttons">
        ${button('taskOtherProfile', this.onOtherChoiceClick_)}</div>`;
    case 'too_many_agents':
      return html`<div class="buttons">
        ${button('retry', this.onRetryClick_)}
        ${button('taskSeeAgents', this.onSeeAgentsClick_)}</div>`;
    default:
      return html`<div class="buttons">
        ${button('retry', this.onRetryClick_)}</div>`;
  }
}
