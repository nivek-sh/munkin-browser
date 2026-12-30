// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from 'chrome://resources/lit/v3_0/lit.rollup.js';

import type {AgentProfilesElement} from './agent_profiles.js';

export function getHtml(this: AgentProfilesElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<settings-section page-title="$i18n{agentsProfiles}">
  <div id="header">
    ${this.isRenaming_ ? html`
      <cr-input id="name" aria-label="$i18n{agentsName}" maxlength="40"
          .value="${this.name_}" @value-changed="${this.onNameValueChanged_}"
          @keydown="${this.onNameKeydown_}">
      </cr-input>
      <cr-button id="nameDone" class="action-button"
          @click="${this.onNameDoneClick_}">
        $i18n{agentsDone}
      </cr-button>
      <cr-button @click="${this.onNameCancelClick_}">$i18n{cancel}</cr-button>
    ` : html`
      <select id="profile" class="md-select"
          aria-label="$i18n{agentsProfiles}" .value="${this.selected_}"
          @change="${this.onProfileChange_}">
        ${this.profiles_.map(profile => html`
          <option value="${profile.id}"
              ?selected="${profile.id === this.selected_}">
            ${profile.name}
          </option>
        `)}
      </select>
      <cr-button id="new" @click="${this.onNewClick_}">
        $i18n{agentsNewProfile}
      </cr-button>
      <cr-button id="duplicate" class="borderless"
          @click="${this.onDuplicateClick_}">
        $i18n{agentsDuplicate}
      </cr-button>
      <cr-button id="rename" class="borderless" @click="${this.onRenameClick_}">
        $i18n{agentsRename}
      </cr-button>
      <cr-button id="delete" class="borderless" @click="${this.onDeleteClick_}">
        $i18n{agentsDelete}
      </cr-button>
    `}
  </div>
  <div id="status">
    ${this.getStatus_()}
    ${this.countWarnings_() ? html`
      · <button class="link warning" id="warnings"
          @click="${this.onWarningsClick_}">
        ${this.getWarningsText_()}
      </button>
    ` : ''}
  </div>
  <div id="message" class="cr-secondary-text" role="status"
      ?error="${this.isError_}">
    ${this.message_}
    ${!this.message_ ? html`$i18n{agentsSavedAtOnce}` : ''}
    ${this.undo_ ? html`
      <button class="link" id="undo" @click="${this.onUndoClick_}">
        $i18n{agentsUndo}
      </button>
    ` : ''}
  </div>

  <h2>$i18n{agentsAi}</h2>
  <div class="help cr-secondary-text">
    ${this.state!.installed.length ? html`$i18n{agentsAiHelp}` :
                                     html`$i18n{agentsAiMissing}`}
  </div>
  ${this.state!.installed.length ? html`
    <settings-agent-ai .choice="${this.getAi_()}"
        .installed="${this.state!.installed}"
        @ai-changed="${this.onAiChanged_}">
    </settings-agent-ai>
  ` : ''}

  <h2 id="spaces">$i18n{agentsSpaces}</h2>
  <div class="help cr-secondary-text">$i18n{agentsSpacesHelp}</div>
  ${this.state!.spaces.map(space => html`
    <div class="cr-row space">
      <div class="name">
        <div class="color" style="background-color: ${space.color}"></div>
        <span class="text-elide" title="${space.name}">${space.name}</span>
      </div>
      <settings-agent-choice levels label="${space.name}"
          data-space="${space.id}" .options="${this.accessOptions_}"
          value="${this.getPermissions_(space).access}"
          @choice-changed="${this.onAccessChoiceChanged_}">
      </settings-agent-choice>
      ${this.getPermissions_(space).access === 'none' ? html`
        <div class="flex cr-secondary-text">
          ${this.keepsSites_(space) ? html`$i18n{agentsKeepsSites}` : ''}
        </div>
      ` : html`
        <button class="summary" data-space="${space.id}"
            aria-label="${this.getSummaryLabel_(space)}"
            @click="${this.onSummaryClick_}">
          <div class="lines">
            ${this.getSummary_(space).map(line => html`
              <div class="text-elide">
                ${line.map((part, i) => html`${i ? ' · ' : ''}<span
                    class="${part.isWarning ? 'warning' : ''}"
                    title="${part.text}">${part.text}</span>`)}
              </div>
            `)}
          </div>
          <cr-icon icon="cr:chevron-right"></cr-icon>
        </button>
      `}
    </div>
  `)}

  <h2 id="everywhere">$i18n{agentsEverywhere}</h2>
  <div class="help cr-secondary-text">$i18n{agentsEverywhereHelp}</div>
  <div class="cr-row">
    <div class="flex cr-padded-text no-min-width">
      $i18n{agentsUploads}
      <div class="cr-secondary-text text-elide">
        ${this.getProfile_().uploads === 'listed' ? html`
          <button class="link ${this.lacksFiles_() ? 'warning' : ''}"
              id="files" @click="${this.onFilesClick_}">
            ${this.getFilesText_()}
          </button>
        ` : html`${this.getUploadsText_()}`}
      </div>
    </div>
    <settings-agent-choice id="uploads" label="$i18n{agentsUploads}"
        .options="${this.uploadOptions_}"
        value="${this.getProfile_().uploads}"
        @choice-changed="${this.onUploadsChoiceChanged_}">
    </settings-agent-choice>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text">
      $i18n{agentsDownloads}
      <div class="cr-secondary-text">$i18n{agentsDownloadsDescription}</div>
    </div>
    <settings-agent-choice id="downloads" label="$i18n{agentsDownloads}"
        .options="${this.askOptions_}"
        value="${this.getProfile_().asks_to_download ? 'ask' : 'block'}"
        @choice-changed="${this.onDownloadsChoiceChanged_}">
    </settings-agent-choice>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text">
      $i18n{agentsForms}
      <div class="cr-secondary-text">$i18n{agentsFormsDescription}</div>
    </div>
    <settings-agent-choice id="forms" label="$i18n{agentsForms}"
        .options="${this.askOptions_}"
        value="${this.getProfile_().asks_to_send_forms ? 'ask' : 'block'}"
        @choice-changed="${this.onFormsChoiceChanged_}">
    </settings-agent-choice>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text">
      $i18n{agentsGivenTabs}
      <div class="cr-secondary-text">$i18n{agentsGivenTabsDescription}</div>
    </div>
    <cr-toggle id="givenTabs" aria-label="$i18n{agentsGivenTabs}"
        ?checked="${this.getProfile_().takes_tabs}"
        @change="${this.onGivenTabsChange_}">
    </cr-toggle>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text">
      $i18n{agentsMaxPages}
      <div class="cr-secondary-text">$i18n{agentsMaxPagesDescription}</div>
    </div>
    <div id="maxPages" role="group" aria-label="$i18n{agentsMaxPages}">
      <cr-button id="lessPages"
          aria-label="$i18n{agentsOneLess}"
          ?disabled="${!this.canHaveLessPages_()}"
          @click="${this.onLessPagesClick_}">
        −
      </cr-button>
      <output>${this.getProfile_().max_pages}</output>
      <cr-button id="morePages"
          aria-label="$i18n{agentsOneMore}"
          ?disabled="${!this.canHaveMorePages_()}"
          @click="${this.onMorePagesClick_}">
        +
      </cr-button>
    </div>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text">
      $i18n{agentsPasswords}
      <div class="cr-secondary-text">$i18n{agentsPasswordsDescription}</div>
    </div>
    <div class="cr-secondary-text">$i18n{agentsAlwaysSo}</div>
  </div>
</settings-section>
${this.dialog_ === 'space' && this.getEditedSpace_() ? html`
  <settings-agent-space-dialog .profile="${this.getProfile_()}"
      .space="${this.getEditedSpace_()!}" .spaces="${this.state!.spaces}"
      .labels="${this.state!.labels}" @close="${this.onDialogClose_}"
      @permissions-changed="${this.onPermissionsChanged_}">
  </settings-agent-space-dialog>
` : ''}
${this.dialog_ === 'files' ? html`
  <settings-agent-files-dialog .files="${this.getProfile_().files}"
      @close="${this.onDialogClose_}"
      @files-changed="${this.onFilesChanged_}">
  </settings-agent-files-dialog>
` : ''}
${this.dialog_ === 'new' ? html`
  <settings-agent-new-profile-dialog
      .names="${this.getOtherNames_(/*isNew=*/ true)}"
      @close="${this.onDialogClose_}"
      @profile-created="${this.onProfileCreated_}">
  </settings-agent-new-profile-dialog>
` : ''}
<!--_html_template_end_-->`;
  // clang-format on
}
