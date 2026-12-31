// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Mojo would need more changes in Chromium's files, and this only sends a few
// messages. The rest of the page goes through here.
/* eslint-disable no-restricted-imports, no-restricted-properties */

import {sendWithPromise} from 'chrome://resources/js/cr.js';

import type {AgentsState, Choice, Mode, Model, QuestionButton, State, StepGroup, TabsToShare, TabToGive} from './types.js';

export interface Question {
  text: string;
  // The ids of the tabs whose pages are shared.
  tabs?: number[];
  selection?: boolean;
  tabList?: boolean;
  // Asks the last question again.
  isRetry?: boolean;
  // The id of the tab that the agent has until it finishes.
  give?: number;
  // It has to do it on the web, with the profile that has this id.
  task?: Choice&{profile: string, mode: Mode};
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

  // It's empty if agents can't be used.
  getAgents: () => sendWithPromise<AgentsState>('getAgents'),
  // The one that the person has chosen in the menu of the tabs, or the one that
  // is showing.
  getTabToGive: (isOffered: boolean) =>
      sendWithPromise<TabToGive|null>('getTabToGive', isOffered),
  getSteps: () => sendWithPromise<StepGroup[]>('getSteps'),
  startAgents: () => chrome.send('startAgents'),
  setAgentProfile: (profile: string) =>
      chrome.send('setAgentProfile', [profile]),
  setAgentMode: (mode: string) => chrome.send('setAgentMode', [mode]),
  // Null for the one of the profile.
  setAgentChoice: (choice: Choice|null) =>
      chrome.send('setAgentChoice', [choice]),
  pauseAgent: (isPaused: boolean) => chrome.send('pauseAgent', [isPaused]),
  seeAgent: () => chrome.send('seeAgent'),
  seeAgents: () => chrome.send('seeAgents'),
  answerAgent: (question: number, {action, reply}: QuestionButton) =>
      chrome.send('answerAgent', [question, action, reply]),
  openRun: (run: string) => chrome.send('openRun', [run]),
  openAgentSettings: () => chrome.send('openAgentSettings'),
  goToSpace: (space: string) => chrome.send('goToSpace', [space]),
};
