// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// What the browser sends to the page. The names are the ones of the C++ side.

export interface Choice {
  program: string;
  model: string;
  effort: string;
}

export interface Program {
  id: string;
  name: string;
}

export interface Model {
  // Empty for the one that the program uses if it isn't told which one.
  id: string;
  name: string;
  efforts: string[];
  defaultEffort: string;
}

export interface Tab {
  tab: number;
  title: string;
  url: string;
}

export interface Source {
  type: 'page'|'selection'|'tabs';
  // None in the conversations that come from the disk.
  tab?: number;
  title?: string;
  url?: string;
  count?: number;
}

export interface Action {
  type: 'group'|'move'|'archive'|'close'|'open'|'bookmark';
  name: string;
  items: Array<{title: string, url: string}>;
}

export interface Proposal {
  title: string;
  actions: Action[];
  // Which ones were accepted, once someone has decided.
  applied?: number[];
}

export interface Message {
  isAnswer: boolean;
  text: string;
  sources?: Source[];
  error?: string;
  errorDetail?: string;
  needsTabs?: boolean;
  proposal?: Proposal;
  isPending?: boolean;
}

export interface State {
  space: string;
  messages: Message[];
  isBusy: boolean;
  programs: Program[];
  choice: Choice;
  defaultChoice: Choice;
  page: Tab|null;
  // How round the corners are, where 1 is the usual.
  roundness: number;
}

export interface TabsToShare {
  tabs: Tab[];
  hasSelection: boolean;
}
