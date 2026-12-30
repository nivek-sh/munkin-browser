// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Mojo would need more changes in Chromium's files, and this only sends a few
// messages. The rest of the page goes through here.
/* eslint-disable no-restricted-imports, no-restricted-properties */

import {sendWithPromise} from 'chrome://resources/js/cr.js';

import type {Choice, Model, State, TabsToShare} from './types.js';

export interface Question {
  text: string;
  // The ids of the tabs whose pages are shared.
  tabs?: number[];
  selection?: boolean;
  tabList?: boolean;
  // Asks the last question again.
  isRetry?: boolean;
}

export const browser = {
  getState: () => sendWithPromise<State>('getState'),
  getModels: (program: string) =>
      sendWithPromise<Model[]>('getModels', program),
  getTabs: () => sendWithPromise<TabsToShare>('getTabs'),
  ask: (question: Question) => chrome.send('ask', [question]),
  stop: () => chrome.send('stop'),
  clear: () => chrome.send('clear'),
  setChoice: (choice: Choice, isDefault: boolean) =>
      chrome.send('setChoice', [choice, isDefault]),
  // Does the actions of the last proposal that are in `indices`.
  apply: (indices: number[]) => chrome.send('apply', [indices]),
  openLink: (url: string) => chrome.send('openLink', [url]),
  close: () => chrome.send('close'),
};
