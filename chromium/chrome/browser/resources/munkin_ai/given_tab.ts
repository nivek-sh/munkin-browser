// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Like browser_proxy.ts, it only sends a few messages.
/* eslint-disable no-restricted-imports, no-restricted-properties */

import '/strings.m.js';

import {ColorChangeUpdater} from 'chrome://resources/cr_components/color_change_listener/colors_css_updater.js';
import {WebUiListenerMixinLit} from 'chrome://resources/cr_elements/web_ui_listener_mixin_lit.js';
import {sendWithPromise} from 'chrome://resources/js/cr.js';
import {loadTimeData} from 'chrome://resources/js/load_time_data.js';
import {CrLitElement, nothing} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {getCss} from './given_tab.css.js';
import {getHtml} from './given_tab.html.js';

interface GivenTabState {
  // The one of the page that the agent has.
  title: string;
  heading: string;
  // Whether what it has to do has been given with the tab.
  hasOrder: boolean;
  asks: boolean;
  roundness: number;
  // The last thing that it has done in the page.
  now?: string;
  time?: number;
}

const MunkinGivenTabElementBase = WebUiListenerMixinLit(CrLitElement);

/**
 * @fileoverview What there is in a tab while an agent has its page.
 */
export class MunkinGivenTabElement extends MunkinGivenTabElementBase {
  static get is() {
    return 'munkin-given-tab';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return this.state_ ? getHtml.bind(this)() : nothing;
  }

  static override get properties() {
    return {
      state_: {type: Object},
      ago_: {type: String},
    };
  }

  protected accessor state_: GivenTabState|null = null;
  protected accessor ago_: string = '';
  private readonly format_ = new Intl.RelativeTimeFormat(
      document.documentElement.lang, {numeric: 'always', style: 'short'});

  override connectedCallback() {
    super.connectedCallback();
    this.addWebUiListener(
        'given-tab', (state: GivenTabState) => this.setState_(state));
    // This page doesn't have what ColorChangeUpdater needs to notice them.
    this.addWebUiListener(
        'colors', () => ColorChangeUpdater.forDocument().refreshColorsCss());
    sendWithPromise<GivenTabState>('getGivenTab')
        .then(state => this.setState_(state));
    setInterval(() => this.updateTime_(), 1000);
  }

  private setState_(state: GivenTabState) {
    this.state_ = state;
    this.style.setProperty('--roundness', String(state.roundness));
    document.title = state.title;
    this.updateTime_();
  }

  private updateTime_() {
    const time = this.state_?.time;
    if (!time) {
      this.ago_ = '';
      return;
    }
    const seconds = Math.max(1, Math.round((Date.now() - time) / 1000));
    this.ago_ = seconds < 60 ?
        this.format_.format(-seconds, 'second') :
        this.format_.format(-Math.floor(seconds / 60), 'minute');
  }

  protected getNow_(): string {
    return this.state_!.now ??
        loadTimeData.getString(this.state_!.hasOrder ? 'working' : 'tellIt');
  }

  protected onAnswerClick_() {
    chrome.send('answerGivenTab');
  }

  protected onSeeClick_() {
    chrome.send('seeGivenTab');
  }

  protected onTakeBackClick_() {
    chrome.send('takeGivenTabBack');
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'munkin-given-tab': MunkinGivenTabElement;
  }
}

customElements.define(MunkinGivenTabElement.is, MunkinGivenTabElement);
