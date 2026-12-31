// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getCss} from './agent_steps.css.js';
import {getHtml} from './agent_steps.html.js';
import {browser} from './browser_proxy.js';
import type {StepGroup, Task} from './types.js';

// How far from the end the new steps keep scrolling the list, in pixels.
const SCROLL_MARGIN = 40;

/**
 * @fileoverview All that the agent has done, over the conversation. Fires
 * `close` when the person has seen it.
 */
export class MunkinAiAgentStepsElement extends CrLitElement {
  static get is() {
    return 'munkin-ai-agent-steps';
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
      groups_: {type: Array},
      isNotableOnly_: {type: Boolean},
    };
  }

  accessor task: Task|null = null;
  protected accessor groups_: StepGroup[] = [];
  protected accessor isNotableOnly_: boolean = false;
  private staysAtEnd_: boolean = true;

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);
    if (changedProperties.has('task')) {
      browser.getSteps().then(groups => {
        // They are gone from here when it stops, but not from the history.
        if (groups.length) {
          this.groups_ = groups;
        }
      });
    }
  }

  override firstUpdated() {
    this.shadowRoot.querySelector<HTMLElement>('#close')!.focus();
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);
    const list = this.getList_();
    if (this.staysAtEnd_) {
      list.scrollTop = list.scrollHeight;
    }
  }

  private getList_(): HTMLElement {
    return this.shadowRoot.querySelector<HTMLElement>('#list')!;
  }

  // The ones that it shows.
  protected getGroups_(): StepGroup[] {
    return !this.isNotableOnly_ ?
        this.groups_ :
        this.groups_
            .map(group => (
              {...group, steps: group.steps.filter(({kind}) => kind)}))
            .filter(({steps}) => steps.length);
  }

  protected getAllText_(): string {
    return loadTimeData.getStringF('taskAllSteps', this.count_(false));
  }

  protected getNotableText_(): string {
    return loadTimeData.getStringF('taskNotableSteps', this.count_(true));
  }

  private count_(isNotable: boolean): number {
    return this.groups_.flatMap(({steps}) => steps)
        .filter(({kind}) => kind || !isNotable)
        .length;
  }

  protected onListScroll_() {
    const {scrollTop, scrollHeight, clientHeight} = this.getList_();
    this.staysAtEnd_ = scrollTop + clientHeight > scrollHeight - SCROLL_MARGIN;
  }

  protected onAllClick_() {
    this.isNotableOnly_ = false;
  }

  protected onNotableClick_() {
    this.isNotableOnly_ = true;
  }

  protected onKeydown_(e: KeyboardEvent) {
    if (e.key === 'Escape') {
      e.preventDefault();
      this.onCloseClick_();
    }
  }

  protected onCloseClick_() {
    this.fire('close');
  }

  protected onRunClick_() {
    browser.openRun(this.task!.run!);
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'munkin-ai-agent-steps': MunkinAiAgentStepsElement;
  }
}

customElements.define(MunkinAiAgentStepsElement.is, MunkinAiAgentStepsElement);
