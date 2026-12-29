// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/tab_strip_state.h"

#include <map>

#include "base/containers/map_util.h"
#include "base/no_destructor.h"

namespace munkin {

namespace {

constexpr char kWhole = 'w';
constexpr char kOut = 'o';

// Without the ones that have nothing special.
std::map<tabs::TabHandle, TabStripState>& GetAll() {
  static base::NoDestructor<std::map<tabs::TabHandle, TabStripState>> states;
  return *states;
}

}  // namespace

TabStripState GetTabStripState(tabs::TabHandle tab) {
  const TabStripState* const state = base::FindOrNull(GetAll(), tab);
  return state ? *state : TabStripState();
}

void SetTabStripState(tabs::TabHandle tab, const TabStripState& state) {
  if (state == TabStripState()) {
    GetAll().erase(tab);
  } else {
    GetAll()[tab] = state;
  }
}

std::string GetTabStripSessionValue(tabs::TabHandle tab) {
  const TabStripState state = GetTabStripState(tab);
  std::string value;
  if (state.is_whole) {
    value += kWhole;
  }
  if (state.is_out) {
    value += kOut;
  }
  return value;
}

TabStripState ParseTabStripSessionValue(std::string_view value) {
  return {.is_whole = value.contains(kWhole), .is_out = value.contains(kOut)};
}

}  // namespace munkin
