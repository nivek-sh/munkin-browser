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

export interface AgentProgram {
  id: string;
  name: string;
  profile: string;
  otherProfiles: string[];
  askPlace: AskPlace;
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

export interface AgentsState {
  isOn: boolean;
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

export const MAX_PAGES = 12;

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
      askPlace: AskPlace): Promise<boolean>;
  removeProgram(id: string): Promise<boolean>;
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
      askPlace: AskPlace) {
    return sendWithPromise<boolean>(
        'editAgentProgram', id, name, profile, otherProfiles, askPlace);
  }

  removeProgram(id: string) {
    return sendWithPromise<boolean>('removeAgentProgram', id);
  }

  static getInstance(): AgentsBrowserProxy {
    return instance || (instance = new AgentsBrowserProxyImpl());
  }

  static setInstance(proxy: AgentsBrowserProxy) {
    instance = proxy;
  }
}

let instance: AgentsBrowserProxy|null = null;
