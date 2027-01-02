// Copyright 2026 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import {html} from '//resources/lit/v3_0/lit.rollup.js';

import type {SettingsAppearanceLayoutPageElement} from './appearance_layout_page.js';

export function getHtml(this: SettingsAppearanceLayoutPageElement) {
  // clang-format off
  return html`<!--_html_template_start_-->
<settings-section page-title="$i18n{layoutPageTitle}">
  <settings-radio-group id="browserLayout" is-horizontal
      pref-key="helium.browser.layout"
      group-aria-label="$i18n{browserLayout}">
    ${this.browserLayoutOptions_.map(item => html`
      <controlled-radio-button class="browser-layout-option"
          name="${item.value}" pref-key="helium.browser.layout"
          label="${item.name}" hide-label-text no-extension-indicator>
        <div class="browser-layout-preview ${item.preview}"
            aria-hidden="true">
          <div class="preview-tabs"><div></div><div></div><div></div></div>
          <div class="preview-toolbar"></div>
          <div class="preview-content"></div>
        </div>
        <div aria-hidden="true">${item.name}</div>
      </controlled-radio-button>
    `)}
  </settings-radio-group>
  <cr-link-row class="hr" id="themeEditor" label="$i18n{themeEditor}"
      sub-label="$i18n{themeEditorDescription}"
      @click="${this.onThemeEditorClick_}" external>
  </cr-link-row>
  <cr-link-row class="hr" id="boosts" label="$i18n{boosts}"
      sub-label="$i18n{boostsDescription}"
      @click="${this.onBoostsClick_}" external>
  </cr-link-row>
  <div class="cr-row">
    <div class="flex cr-padded-text" aria-hidden="true">
      $i18n{corners}
      <div class="cr-secondary-text">$i18n{cornersDescription}</div>
    </div>
    <settings-dropdown-menu id="corners" label="$i18n{corners}"
        pref-key="munkin.layout.corners"
        .menuOptions="${this.cornersOptions_}">
    </settings-dropdown-menu>
  </div>
  <div class="cr-row">
    <div class="flex cr-padded-text" aria-hidden="true">
      $i18n{archiveAfter}
      <div class="cr-secondary-text">$i18n{archiveAfterDescription}</div>
    </div>
    <settings-dropdown-menu id="archiveAfter" label="$i18n{archiveAfter}"
        pref-key="munkin.archive.after_days"
        .menuOptions="${this.archiveAfterOptions_}">
    </settings-dropdown-menu>
  </div>
  ${this.tabStripUnificationEnabled_ ? html`
    <settings-toggle-button class="hr" id="tabScrollAutoShowOnOverflow"
        ?hidden="${this.showVerticalSettings_()}"
        pref-key="tab_scroll_buttons.pinned_to_tabstrip"
        label="$i18n{tabScrollAutoShowOnOverflow}">
    </settings-toggle-button>
  ` : ''}
  <settings-toggle-button class="hr"
      ?hidden="${!this.showVerticalSettings_()}"
      pref-key="helium.browser.vertical_right_aligned"
      label="$i18n{tabStripRightAlign}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      ?hidden="${!this.showVerticalSettings_()}"
      pref-key="munkin.layout.full_height_tabs"
      label="$i18n{fullHeightTabs}"
      sub-label="$i18n{fullHeightTabsDescription}">
  </settings-toggle-button>
  <div class="cr-row" ?hidden="${!this.showVerticalSettings_()}">
    <div class="flex cr-padded-text" aria-hidden="true">
      $i18n{bookmarksPlace}
      <div class="cr-secondary-text">$i18n{bookmarksPlaceDescription}</div>
    </div>
    <settings-dropdown-menu id="bookmarksPlace" label="$i18n{bookmarksPlace}"
        pref-key="munkin.bookmarks.column"
        .menuOptions="${this.bookmarksPlaceOptions_}">
    </settings-dropdown-menu>
  </div>
  <settings-toggle-button class="hr"
      ?hidden="${!this.showVerticalSettings_()}"
      pref-key="munkin.bookmarks.auto_hide"
      label="$i18n{autoHideBookmarks}"
      sub-label="$i18n{autoHideBookmarksDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr" disabled
      ?hidden="${!this.showVerticalTabsExpandOnHoverSetting_() ||
                 !this.isExpandOnHoverForcedByZenMode_()}"
      pref-key="synthetic.settings.helium.forced_expand_on_hover"
      label="$i18n{showVerticalTabsExpandOnHover}">
  </settings-toggle-button>
  <settings-toggle-button class="hr" id="showVerticalTabsExpandOnHover"
      ?hidden="${!this.showVerticalTabsExpandOnHoverSetting_() ||
                 this.isExpandOnHoverForcedByZenMode_()}"
      pref-key="vertical_tabs.expand_on_hover"
      label="$i18n{showVerticalTabsExpandOnHover}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      ?hidden="${!this.showCenteredLocationBarSetting_()}"
      pref-key="helium.browser.centered_location_bar"
      label="$i18n{centeredLocationBar}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="munkin.search.centered"
      label="$i18n{centeredSearch}"
      sub-label="$i18n{centeredSearchDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="helium.browser.minimal_location_bar"
      label="$i18n{minimalLocationBar}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="munkin.ai.enabled"
      label="$i18n{ai}"
      sub-label="$i18n{aiDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="munkin.spaces.ask_for_links"
      label="$i18n{askForSpace}"
      sub-label="$i18n{askForSpaceDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="munkin.folders.sleep_tabs"
      label="$i18n{sleepFolderTabs}"
      sub-label="$i18n{sleepFolderTabsDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="munkin.strip.enabled"
      label="$i18n{strip}"
      sub-label="$i18n{stripDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="munkin.glance.enabled"
      label="$i18n{glance}"
      sub-label="$i18n{glanceDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="munkin.glance.pins"
      label="$i18n{glanceForPins}"
      sub-label="$i18n{glanceForPinsDescription}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="helium.browser.show_progress_bar"
      label="$i18n{showProgressBar}">
  </settings-toggle-button>
  <settings-toggle-button class="hr"
      pref-key="helium.browser.zen_mode"
      label="$i18n{browserZenMode}"
      sub-label="$i18n{browserZenModeDescription}">
  </settings-toggle-button>
  <div class="list-frame indented-toggles"
      ?hidden="${!this.zenModePref_?.value}">
    <settings-toggle-button class="hr"
        pref-key="helium.browser.zen_mode_sidebar_pinned"
        ?hidden="${!this.showVerticalSettings_()}"
        label="$i18n{zenModePinSidebar}">
    </settings-toggle-button>
    <settings-toggle-button class="hr"
        pref-key="helium.browser.zen_mode_top_chrome_pinned"
        label="$i18n{zenModePinToolbar}">
    </settings-toggle-button>
  </div>
</settings-section>
<!--_html_template_end_-->`;
  // clang-format on
}
