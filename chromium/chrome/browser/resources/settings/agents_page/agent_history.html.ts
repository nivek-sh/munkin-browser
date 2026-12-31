// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentHistoryElement} from './agent_history.js';
import {HistoryTab} from './agent_history.js';

export function getHtml(this: AgentHistoryElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<settings-subpage page-title="$i18n{agentsHistory}"
    route-path="${this.routePath}">
  ${this.isEmpty_() ? html`
    <div class="none cr-secondary-text">$i18n{agentsHistoryEmpty}</div>
  ` : ''}
  ${this.runs_.length ? html`
    <cr-tabs .tabNames="${this.getTabs_()}" .selected="${this.tab_}"
        @selected-changed="${this.onSelectedChanged_}">
    </cr-tabs>
    ${this.tab_ === HistoryTab.RUNS ? html`
      <div id="tools">
        <select id="program" class="md-select"
            aria-label="$i18n{agentsHistoryFilter}"
            @change="${this.onProgramChange_}">
          <option value="" ?selected="${!this.program_}">
            $i18n{agentsHistoryAll}
          </option>
          ${this.getPrograms_().map(program => html`
            <option value="${program}" ?selected="${this.program_ === program}">
              ${program}
            </option>
          `)}
        </select>
        <cr-checkbox id="notableOnly" ?checked="${this.isNotableOnly_}"
            @change="${this.onNotableOnlyChange_}">
          $i18n{agentsHistoryNotableOnly}
        </cr-checkbox>
        ${this.site_ ? html`
          <div class="filter">
            <span>${this.getSiteFilter_()}</span>
            <cr-icon-button id="everySite" iron-icon="cr:close"
                title="$i18n{agentsHistoryEverySite}"
                @click="${this.onEverySiteClick_}">
            </cr-icon-button>
          </div>
        ` : ''}
        <cr-button id="delete" @click="${this.onDeleteClick_}">
          $i18n{agentsHistoryDelete}
        </cr-button>
      </div>
      ${this.hasNoMatch_() ? html`
        <div class="none">
          <div class="cr-secondary-text">$i18n{agentsHistoryNoMatch}</div>
          <cr-button id="clear" @click="${this.onClearClick_}">
            $i18n{agentsHistoryClear}
          </cr-button>
        </div>
      ` : ''}
      ${this.getShown_().map(({run, startsDay}) => html`
        ${startsDay ? html`<h2>${run.day}</h2>` : ''}
        <button class="run" data-id="${run.id}" @click="${this.onRunClick_}">
          <span class="about">
            <span class="head">
              <span class="name">
                ${run.program}
                ${run.profile ? html`
                  <span class="cr-secondary-text">· ${run.profile}</span>
                ` : ''}
              </span>
              <span class="cr-secondary-text">${run.time}</span>
            </span>
            <span class="summary cr-secondary-text">${run.summary}</span>
            ${this.hasNotable_(run) ? html`
              <span class="notable">
                ${run.isWorking ? html`
                  <span class="working">$i18n{agentsHistoryWorking}</span>
                ` : ''}
                ${run.failures ? html`
                  <span><span class="mark failure" aria-hidden="true">!</span>
                    ${run.failures}</span>
                ` : ''}
                ${run.questions ? html`
                  <span><span class="mark question" aria-hidden="true">?</span>
                    ${run.questions}</span>
                ` : ''}
                ${run.files ? html`
                  <span><span class="mark" aria-hidden="true">↕</span>
                    ${run.files}</span>
                ` : ''}
              </span>
            ` : ''}
          </span>
          <cr-icon icon="cr:chevron-right"></cr-icon>
        </button>
      `)}
      ${this.hasMoreRuns_() ? html`
        <div class="more">
          <cr-button id="older" @click="${this.onOlderClick_}">
            $i18n{agentsHistoryOlder}
          </cr-button>
        </div>
      ` : ''}
    ` : html`
      <settings-agent-sites .sites="${this.sites_}"
          .colors="${this.getColors_()}" @see-site="${this.onSeeSite_}">
      </settings-agent-sites>
    `}
  ` : ''}
</settings-subpage>
<cr-toast id="toast" duration="5000">
  <div>$i18n{agentsHistoryDeleted}</div>
</cr-toast>
${this.isDeleting_ ? html`
  <cr-dialog id="dialog" show-on-attach @close="${this.onDialogClose_}">
    <div slot="title">$i18n{agentsHistoryDeleteTitle}</div>
    <div slot="body">
      <select id="what" class="md-select"
          aria-label="$i18n{agentsHistoryDeleteWhat}">
        <option value="">$i18n{agentsHistoryDeleteAll}</option>
        ${this.getPrograms_().map(program => html`
          <option value="${program}"
              ?selected="${this.program_ === program}">
            ${this.getDeleteName_(program)}
          </option>
        `)}
      </select>
      <div class="cr-secondary-text">$i18n{agentsHistoryDeleteBody}</div>
    </div>
    <div slot="button-container">
      <cr-button class="cancel-button" @click="${this.onCancelClick_}">
        $i18n{cancel}
      </cr-button>
      <cr-button id="confirm" class="action-button"
          @click="${this.onConfirmClick_}">
        $i18n{agentsHistoryDeleteButton}
      </cr-button>
    </div>
  </cr-dialog>
` : ''}
<!--_html_template_end_-->`;
  // clang-format on
}
