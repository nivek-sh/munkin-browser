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

export interface TabToGive extends Tab {
  // Why it can't be given to the agent, or empty if it can.
  problem: string;
}

export interface Source {
  type: 'page'|'selection'|'tabs'|'given'|'picture';
  // None in the conversations that come from the disk.
  tab?: number;
  title?: string;
  url?: string;
  count?: number;
  // A small JPEG, in base64.
  picture?: string;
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

// What the AI has done on the web.
export interface Task {
  state: 'working'|'done'|'stopped'|'failed';
  // The name of the one that does it.
  program: string;
  // In milliseconds, once it begins.
  start?: number;
  end?: number;
  // How many things it has done, or empty.
  summary?: string;
  // Where it is in the history, if it's there.
  run?: string;
}

export interface Message {
  isAnswer: boolean;
  text: string;
  sources?: Source[];
  // The name of the profile of the agent that has to do it, only for what the
  // person asks for. It's empty if there wasn't any.
  agentProfile?: string;
  task?: Task;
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

export interface AgentProfile {
  // Empty for the one that only uses the space.
  id: string;
  name: string;
  hint: string;
}

// These numbers are the ones of the C++ side.
export interface QuestionButton {
  action: number;
  reply: number;
  text: string;
  isMain: boolean;
}

export interface AgentQuestion {
  id: number;
  sentence: Array<{text: string, isStrong: boolean}>;
  quote: string;
  warnings: string[];
  file: string;
  fileDetails: string;
  reason: string;
  buttons: QuestionButton[];
  // The ones that change the profile.
  lasting: QuestionButton[];
  hasPage: boolean;
}

export interface LiveTask {
  state: 'working'|'asks'|'paused'|'control';
  step: string;
  // Whether there's something to see.
  canSee: boolean;
  isPaused?: boolean;
  site?: string;
  url?: string;
  question?: AgentQuestion;
}

// A task in another space.
export interface OtherTask {
  space: string;
  asks: boolean;
  text: string;
}

// They are the ones of agent_mode.h.
export type Mode = 'supervised'|'browse'|'auto'|'full-access';

export interface AgentsState {
  space: string;
  spaceName: string;
  // Whether the person has let the AI use the browser.
  hasStarted: boolean;
  profiles: AgentProfile[];
  // What the space uses.
  profile: string;
  // How much it does without asking.
  mode: Mode;
  choice: Choice;
  // Whether that isn't what the profile has.
  isChanged: boolean;
  // The ids of the ones that can do it.
  programs: string[];
  // The error when there are too many agents.
  limit: string;
  live: LiveTask|null;
  others: OtherTask[];
}

export interface AgentStep {
  text: string;
  result: string;
  error: string;
  kind: 'question'|'allowed'|'failure'|'file'|'';
}

export interface StepGroup {
  // Empty for what isn't in any.
  site: string;
  url: string;
  count: string;
  steps: AgentStep[];
}

export interface TabsToShare {
  tabs: Tab[];
  hasSelection: boolean;
}
