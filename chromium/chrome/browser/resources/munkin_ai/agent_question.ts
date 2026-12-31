// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getCss} from './agent_question.css.js';
import {getHtml} from './agent_question.html.js';
import {browser} from './browser_proxy.js';
import type {AgentQuestion, QuestionButton} from './types.js';

// The person may be in the middle of a click when there's another question.
const TIME_TO_READ = 500;

/**
 * @fileoverview What the agent asks the person. It's the same question as in
 * the button of the AI, and the first answer counts. It never takes the focus.
 */
export class MunkinAiAgentQuestionElement extends CrLitElement {
  static get is() {
    return 'munkin-ai-agent-question';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      question: {type: Object},
      program: {type: String},
      canAnswer_: {type: Boolean},
      closed_: {type: Number},
    };
  }

  accessor question: AgentQuestion|null = null;
  // The name of the one that asks.
  accessor program: string = '';
  protected accessor canAnswer_: boolean = false;
  // The id of the one that the person has left for later.
  protected accessor closed_: number = 0;
  private timer_: number = 0;

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    if (changedProperties.has('question')) {
      const last = changedProperties.get('question');
      // It's another one too if the file isn't the same.
      if (last?.id !== this.question?.id ||
          last?.file !== this.question?.file) {
        this.canAnswer_ = false;
        clearTimeout(this.timer_);
        this.timer_ = setTimeout(() => this.canAnswer_ = true, TIME_TO_READ);
      }
    }
  }

  protected isShown_(): boolean {
    return !!this.question && this.question.id !== this.closed_;
  }

  protected getLabel_(): string {
    return loadTimeData.getStringF('taskAsks', this.program);
  }

  // The answers that last are in a menu, and seeing the page too if it has to
  // be there.
  protected hasMenu_(): boolean {
    return !!this.question?.lasting.length;
  }

  protected onButtonClick_(e: Event) {
    const {index, lasting} = (e.currentTarget as HTMLElement).dataset;
    const buttons = lasting ? this.question!.lasting : this.question!.buttons;
    this.press_(buttons[Number(index)]!);
  }

  private press_(button: QuestionButton) {
    if (!this.canAnswer_) {
      return;
    }
    if (button.action === 4) {
      this.closed_ = this.question!.id;
    }
    browser.answerAgent(this.question!.id, button);
  }

  protected onSeeClick_() {
    browser.seeAgent();
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'munkin-ai-agent-question': MunkinAiAgentQuestionElement;
  }
}

customElements.define(
    MunkinAiAgentQuestionElement.is, MunkinAiAgentQuestionElement);
