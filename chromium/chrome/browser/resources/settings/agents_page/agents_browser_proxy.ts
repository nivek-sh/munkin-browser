// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {sendWithPromise} from 'chrome://resources/js/cr.js';

/** @fileoverview The programs that use the browser, and what they can do. */

export type SpaceAccess = 'none'|'read'|'act';

// These two have the names of munkin::AgentProfile::ToValue().
export interface SpacePermissions {
  access: SpaceAccess;
  allowed: string[];
  blocked: string[];
  // Whether it asks for the sites that are in neither list.
  asks: boolean;
  requires_container: boolean;
}

export interface AiChoice {
  program: string;
  // Empty for the ones that the program uses on its own.
  model: string;
  effort: string;
}

export interface AiEffort {
  id: string;
  name: string;
}

export interface AiModel {
  // Empty for the one that the program uses on its own.
  id: string;
  name: string;
  efforts: AiEffort[];
  // Empty if the model can go without one.
  defaultEffort: string;
}

export interface AgentProfile {
  id: string;
  name: string;
  // By the ids of the spaces.
  spaces: Record<string, SpacePermissions>;
  // SpacePermissions.asks of the spaces that aren't there yet.
  asks_by_default: boolean;
  uploads: 'none'|'ask'|'listed';
  files: string[];
  asks_to_download: boolean;
  asks_to_send_forms: boolean;
  takes_tabs: boolean;
  max_pages: number;
  // AgentsState.defaultAi if it isn't here.
  ai?: AiChoice;
}

// Where the person can answer what a program asks to do.
export enum AskPlace {
  MUNKIN = 'munkin',
  PROGRAM = 'program',
  PROGRAM_FOR_ALL = 'program_for_all',
}

// How much a program does without asking the person.
export enum ProgramMode {
  SUPERVISED = 'supervised',
  BROWSE = 'browse',
  AUTO = 'auto',
  FULL = 'full-access',
  // The one that the program says that it's in.
  PROGRAM = 'program',
}

// The ids of the name and the explanation of each one, in order.
export const MODE_TEXTS: Record<ProgramMode, {name: string, help: string}> = {
  [ProgramMode.SUPERVISED]:
      {name: 'agentsModeSupervised', help: 'agentsModeSupervisedHelp'},
  [ProgramMode.BROWSE]:
      {name: 'agentsModeBrowse', help: 'agentsModeBrowseHelp'},
  [ProgramMode.AUTO]: {name: 'agentsModeAuto', help: 'agentsModeAutoHelp'},
  [ProgramMode.FULL]: {name: 'agentsModeFull', help: 'agentsModeFullHelp'},
  [ProgramMode.PROGRAM]:
      {name: 'agentsModeProgram', help: 'agentsModeProgramHelp'},
};

export interface AgentProgram {
  id: string;
  name: string;
  profile: string;
  otherProfiles: string[];
  askPlace: AskPlace;
  mode: ProgramMode;
  // Such as "2 hours ago". Empty if it's never been used.
  lastUsed: string;
  // The files of the programs that are connected with its key.
  openers: string[];
}

export interface AgentSpace {
  id: string;
  name: string;
  // Empty if it has none.
  color: string;
  // The same in the spaces with the same sessions. Empty for the ones without
  // a container.
  container: string;
}

export interface InstalledProgram {
  id: string;
  name: string;
}

// What happens to the agents when the last window closes.
export type LastWindow = 'ask'|'keep'|'stop';

export const MOST_AGENTS = 12;

export interface AgentsState {
  isOn: boolean;
  maxAgents: number;
  // How long the history is kept, or 0 if it isn't.
  daysToKeep: number;
  // Such as "Ctrl+Shift+X", or empty.
  stopShortcut: string;
  lastWindow: LastWindow;
  profiles: AgentProfile[];
  programs: AgentProgram[];
  spaces: AgentSpace[];
  installed: InstalledProgram[];
  // The one of the column of the AI.
  defaultAi: AiChoice;
  // The sites where no agent goes.
  blockedSites: string[];
  // How to show some of the sites, if it isn't as they are.
  labels: Record<string, string>;
}

export interface ParsedSite {
  site?: string;
  label?: string;
  error?: 'invalid'|'path'|'wide';
}

export interface ConnectResult {
  // It isn't there if it couldn't be authorized.
  wasAdded?: boolean;
  // How to add it by hand if it wasn't.
  command?: string;
  json?: string;
}

export interface SelectedFile {
  path?: string;
  notAllowed?: boolean;
}

// What agents can do in a site: nothing special, to go without asking, or not to
// go, which can be for all of them.
export type SiteState = ''|'allowed'|'blocked'|'everywhere';

// A site where an agent has been. The texts are to be shown.
export interface VisitedSite {
  // The same for the ones that have the same name in the lists and are in the
  // same space.
  place: string;
  host: string;
  // How the lists have it.
  label: string;
  // The id of its space, and how it's called.
  space: string;
  spaceName: string;
  // The name of the one that the agent had, and whether it can still go there.
  profile: string;
  canGo: boolean;
  state: SiteState;
  // The ones of the lists that decide its state, or empty.
  rules: string;
  summary: string;
}

// What an agent has done without resting for long. The texts are to be shown.
export interface AgentRun {
  id: string;
  // The names that they had.
  program: string;
  profile: string;
  day: string;
  time: string;
  // Whether it's still at it.
  isWorking: boolean;
  summary: string;
  // How many there are, or empty if there are none.
  failures: string;
  questions: string;
  files: string;
  // VisitedSite.place of each one.
  places: string[];
}

export interface AgentHistory {
  // The last one first.
  runs: AgentRun[];
  // Of all of them.
  sites: VisitedSite[];
}

export interface AgentStep {
  time: string;
  text: string;
  // What has come out of it, or empty.
  result: string;
  // Empty if it went well.
  error: string;
  // Empty if it's a usual one.
  kind: ''|'question'|'allowed'|'failure'|'file';
  // VisitedSite.place, or empty if it has nothing to do with one.
  place: string;
}

export interface AgentRunDetails {
  program: string;
  profile: string;
  // Whether there's still one with that name.
  hasProfile: boolean;
  time: string;
  isWorking: boolean;
  steps: AgentStep[];
  sites: VisitedSite[];
}

export interface SitesChanged {
  // What to tell the person.
  message: string;
  canUndo: boolean;
}

export const MAX_PAGES = 12;

// Returns the colors of the spaces, by their ids.
export function getSpaceColors(state: AgentsState|null): Record<string, string> {
  return Object.fromEntries(
      (state?.spaces || []).map(space => [space.id, space.color]));
}

// The state changes with the event 'agents-changed'.
export interface AgentsBrowserProxy {
  getState(): Promise<AgentsState>;
  setOn(isOn: boolean): Promise<boolean>;
  saveProfile(profile: AgentProfile): Promise<boolean>;
  removeProfile(id: string): Promise<boolean>;
  parseSites(texts: string[], isAllowed: boolean): Promise<ParsedSite[]>;
  setBlockedSites(sites: string[]): Promise<boolean>;
  setLastWindow(lastWindow: LastWindow): Promise<boolean>;
  selectFile(isFolder: boolean): Promise<SelectedFile>;
  // At least with the efforts of the model of `choice`.
  getModels(program: string): Promise<AiModel[]>;
  connectProgram(kind: string, name: string, profile: string):
      Promise<ConnectResult>;
  editProgram(
      id: string, name: string, profile: string, otherProfiles: string[],
      askPlace: AskPlace, mode: ProgramMode): Promise<boolean>;
  removeProgram(id: string): Promise<boolean>;
  setMaxAgents(maxAgents: number): Promise<boolean>;
  setDaysToKeep(days: number): Promise<boolean>;
  // Returns why it can't be, or empty if it can.
  setStopShortcut(shortcut: string): Promise<''|'simple'|'taken'>;
  // While it is, the shortcuts of the whole computer don't do anything.
  setIsTypingShortcut(isTyping: boolean): Promise<boolean>;
  getRuns(): Promise<AgentHistory>;
  // Returns null if it isn't in the history anymore.
  getRun(id: string): Promise<AgentRunDetails|null>;
  // Deletes the ones of a program, or all of them if it's empty.
  deleteRuns(program: string): Promise<boolean>;
  changeSites(sites: VisitedSite[], state: SiteState): Promise<SitesChanged>;
  // Takes back the last changeSites(). Returns whether it could.
  undoSites(): Promise<boolean>;
}

export class AgentsBrowserProxyImpl implements AgentsBrowserProxy {
  getState() {
    return sendWithPromise<AgentsState>('getAgents');
  }

  setOn(isOn: boolean) {
    return sendWithPromise<boolean>('setAgentsOn', isOn);
  }

  saveProfile(profile: AgentProfile) {
    return sendWithPromise<boolean>('saveAgentProfile', profile);
  }

  removeProfile(id: string) {
    return sendWithPromise<boolean>('removeAgentProfile', id);
  }

  parseSites(texts: string[], isAllowed: boolean) {
    return sendWithPromise<ParsedSite[]>('parseAgentSites', texts, isAllowed);
  }

  setBlockedSites(sites: string[]) {
    return sendWithPromise<boolean>('setAgentBlockedSites', sites);
  }

  setLastWindow(lastWindow: LastWindow) {
    return sendWithPromise<boolean>('setAgentsLastWindow', lastWindow);
  }

  selectFile(isFolder: boolean) {
    return sendWithPromise<SelectedFile>('selectAgentFile', isFolder);
  }

  getModels(program: string) {
    return sendWithPromise<AiModel[]>('getAgentModels', program);
  }

  connectProgram(kind: string, name: string, profile: string) {
    return sendWithPromise<ConnectResult>(
        'connectAgentProgram', kind, name, profile);
  }

  editProgram(
      id: string, name: string, profile: string, otherProfiles: string[],
      askPlace: AskPlace, mode: ProgramMode) {
    return sendWithPromise<boolean>(
        'editAgentProgram', id, name, profile, otherProfiles, askPlace,
        mode);
  }

  removeProgram(id: string) {
    return sendWithPromise<boolean>('removeAgentProgram', id);
  }

  setMaxAgents(maxAgents: number) {
    return sendWithPromise<boolean>('setMaxAgents', maxAgents);
  }

  setDaysToKeep(days: number) {
    return sendWithPromise<boolean>('setAgentsDaysToKeep', days);
  }

  setStopShortcut(shortcut: string) {
    return sendWithPromise<''|'simple'|'taken'>(
        'setAgentsStopShortcut', shortcut);
  }

  setIsTypingShortcut(isTyping: boolean) {
    return sendWithPromise<boolean>('setIsTypingAgentsShortcut', isTyping);
  }

  getRuns() {
    return sendWithPromise<AgentHistory>('getAgentRuns');
  }

  getRun(id: string) {
    return sendWithPromise<AgentRunDetails|null>('getAgentRun', id);
  }

  deleteRuns(program: string) {
    return sendWithPromise<boolean>('deleteAgentRuns', program);
  }

  changeSites(sites: VisitedSite[], state: SiteState) {
    return sendWithPromise<SitesChanged>('changeAgentSites', sites, state);
  }

  undoSites() {
    return sendWithPromise<boolean>('undoAgentSites');
  }

  static getInstance(): AgentsBrowserProxy {
    return instance || (instance = new AgentsBrowserProxyImpl());
  }

  static setInstance(proxy: AgentsBrowserProxy) {
    instance = proxy;
  }
}

let instance: AgentsBrowserProxy|null = null;
