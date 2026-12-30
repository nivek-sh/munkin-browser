// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {loadTimeData} from '../i18n_setup.js';

import type {AgentProfile, AgentSpace, SpacePermissions} from './agents_browser_proxy.js';

/** @fileoverview What the pieces of the page of agents know about a profile. */

export function getPermissions(
    profile: AgentProfile, space: string): SpacePermissions {
  return profile.spaces[space] || {
    access: 'none',
    allowed: [],
    blocked: [],
    asks: profile.asks_by_default,
    requires_container: false,
  };
}

/** Returns the spaces with the same sessions as `space`. */
export function getSharingSpaces(
    space: AgentSpace, spaces: AgentSpace[]): AgentSpace[] {
  return spaces.filter(
      other => other.id !== space.id && other.container === space.container);
}

export function hasOwnContainer(
    space: AgentSpace, spaces: AgentSpace[]): boolean {
  return !!space.container && !getSharingSpaces(space, spaces).length;
}

/** Whether the agent can open pages in `space`, besides reading in it. */
export function lacksContainer(
    permissions: SpacePermissions, space: AgentSpace,
    spaces: AgentSpace[]): boolean {
  return permissions.access === 'act' && permissions.requires_container &&
      !hasOwnContainer(space, spaces);
}

export function joinNames(names: string[]): string {
  return new Intl.ListFormat(document.documentElement.lang || undefined)
      .format(names);
}

/** Returns the first ones of `names`, and how many more there are. */
export function shortenList(names: string[], count: number): string {
  const first = names.slice(0, count).join(', ');
  return names.length > count ?
      loadTimeData.getStringF('agentsAndMore', first, names.length - count) :
      first;
}

/**
 * Returns what's wrong with `name` for a profile, or nothing. `others` are the
 * names of the other ones.
 */
export function getNameError(name: string, others: string[]): string {
  const clean = name.trim().toLowerCase();
  if (!clean) {
    return loadTimeData.getString('agentsNeedsName');
  }
  return others.some(other => other.toLowerCase() === clean) ?
      loadTimeData.getString('agentsNameTaken') :
      '';
}
