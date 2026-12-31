// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';

import {getCss} from './agent_card.css.js';
import {getHtml} from './agent_card.html.js';
import {browser} from './browser_proxy.js';
import {describeDuration} from './duration.js';
import type {LiveTask, Task} from './types.js';

const STATES = {
  asks: 'taskNowAsks',
  control: 'taskInControl',
  paused: 'taskNowPaused',
  working: 'taskWorking',
};

/**
 * @fileoverview What the AI is doing on the web. It's always as high, whatever
 * it does. Fires `see-steps` when the person wants all that it has done.
 */
export class MunkinAiAgentCardElement extends CrLitElement {
  static get is() {
    return 'munkin-ai-agent-card';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      task: {type: Object},
      live: {type: Object},
      time_: {type: String},
    };
  }

  accessor task: Task|null = null;
  // Null for a moment when it starts.
  accessor live: LiveTask|null = null;
  protected accessor time_: string = '';
  private timer_: number = 0;

  override connectedCallback() {
    super.connectedCallback();
    this.timer_ = setInterval(() => this.updateTime_(), 5000);
  }

  override disconnectedCallback() {
    super.disconnectedCallback();
    clearInterval(this.timer_);
  }

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    if (changedProperties.has('task')) {
      this.updateTime_();
    }
  }

  private updateTime_() {
    const start = this.task?.start;
    this.time_ = start ? describeDuration(Date.now() - start) : '';
  }

  protected getState_(): string {
    return loadTimeData.getString(STATES[this.live?.state ?? 'working']);
  }

  protected isWorking_(): boolean {
    return !this.live || this.live.state === 'working';
  }

  protected getLabel_(): string {
    return loadTimeData.getStringF('taskCard', this.task?.program ?? '');
  }

  protected onSeeClick_() {
    browser.seeAgent();
  }

  protected onPauseClick_() {
    browser.pauseAgent(!this.live?.isPaused);
  }

  protected onStopClick_() {
    browser.stop();
  }

  protected onStepsClick_() {
    this.fire('see-steps');
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'munkin-ai-agent-card': MunkinAiAgentCardElement;
  }
}

customElements.define(MunkinAiAgentCardElement.is, MunkinAiAgentCardElement);
