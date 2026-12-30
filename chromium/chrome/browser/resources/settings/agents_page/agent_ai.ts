// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {CrLitElement} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import type {PropertyValues} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import {loadTimeData} from '../i18n_setup.js';

import {getCss} from './agent_ai.css.js';
import {getHtml} from './agent_ai.html.js';
import type {AiChoice, AiEffort, AiModel, InstalledProgram} from './agents_browser_proxy.js';
import {AgentsBrowserProxyImpl} from './agents_browser_proxy.js';

/**
 * @fileoverview The lists to choose the provider, the model and the reasoning.
 * What each program tells is what there is to choose. It fires 'ai-changed'
 * with the new AiChoice.
 */
export class AgentAiElement extends CrLitElement {
  static get is() {
    return 'settings-agent-ai';
  }

  static override get styles() {
    return getCss();
  }

  override render() {
    return getHtml.bind(this)();
  }

  static override get properties() {
    return {
      choice: {type: Object},
      installed: {type: Array},
      models_: {type: Array},
    };
  }

  accessor choice: AiChoice = {program: '', model: '', effort: ''};
  accessor installed: InstalledProgram[] = [];
  // Null until the program tells them.
  protected accessor models_: AiModel[]|null = null;

  override willUpdate(changedProperties: PropertyValues<this>) {
    super.willUpdate(changedProperties);

    const last = changedProperties.get('choice');
    if (last && last.program !== this.choice.program) {
      this.models_ = null;
    }
  }

  override updated(changedProperties: PropertyValues<this>) {
    super.updated(changedProperties);

    // Some programs only tell the efforts of a model after choosing it.
    const last = changedProperties.get('choice');
    if (changedProperties.has('choice') &&
        (last?.program !== this.choice.program ||
         last.model !== this.choice.model)) {
      this.loadModels_();
    }
  }

  private async loadModels_() {
    const choice = this.choice;
    if (!choice.program) {
      return;
    }
    const models = await AgentsBrowserProxyImpl.getInstance().getModels(choice);
    if (choice.program === this.choice.program) {
      this.models_ = models;
    }
  }

  private getModel_(): AiModel|undefined {
    return this.models_?.find(model => model.id === this.choice.model);
  }

  /** Returns the models, with the one of the program and the chosen one. */
  protected getModels_(): Array<{id: string, name: string}> {
    if (!this.models_) {
      return [{
        id: this.choice.model,
        name: loadTimeData.getString('agentsLoadingModels'),
      }];
    }
    const own = this.models_.find(model => !model.id);
    const {model} = this.choice;
    return [
      {
        id: '',
        name: own?.name ?
            `${own.name} (${loadTimeData.getString('agentsByDefault')})` :
            loadTimeData.getString('agentsOwnModel'),
      },
      ...this.models_.filter(model => model.id),
      // It's used even if the program doesn't list it.
      ...(model && !this.getModel_() ? [{id: model, name: model}] : []),
    ];
  }

  protected getEffort_(): string {
    return this.choice.effort || this.getModel_()?.defaultEffort || '';
  }

  protected getEfforts_(): AiEffort[] {
    const model = this.getModel_();
    return [
      ...(model?.defaultEffort ?
              [] :
              [{id: '', name: loadTimeData.getString('agentsOwnEffort')}]),
      ...(model?.efforts || []),
    ];
  }

  protected hasEfforts_(): boolean {
    return !!this.getModel_()?.efforts.length;
  }

  protected onProgramChange_(e: Event) {
    const program = (e.target as HTMLSelectElement).value;
    this.fire('ai-changed', {program, model: '', effort: ''});
  }

  protected onModelChange_(e: Event) {
    const id = (e.target as HTMLSelectElement).value;
    const model = this.models_!.find(model => model.id === id);
    const {program, effort} = this.choice;
    const keepsEffort = model?.efforts.some(other => other.id === effort);
    this.fire('ai-changed', {
      program,
      model: id,
      effort: keepsEffort ? effort : model?.defaultEffort || '',
    });
  }

  protected onEffortChange_(e: Event) {
    const effort = (e.target as HTMLSelectElement).value;
    this.fire('ai-changed', {...this.choice, effort});
  }
}

declare global {
  interface HTMLElementTagNameMap {
    'settings-agent-ai': AgentAiElement;
  }
}

customElements.define(AgentAiElement.is, AgentAiElement);
