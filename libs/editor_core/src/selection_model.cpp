// Copyright (C) 2026 Vorlie
// This file is part of Iota Studio.
//
// Iota Studio is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Iota Studio is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
//
// See the LICENSE file for the full license text.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "iota/editor_core/selection_model.hpp"

#include <algorithm>

namespace iota::editor_core {

void ElementSelection::selectComposition(int ci) {
  primaryCompIdx = ci;
  primaryElemIdx = -1;
  selectedElements.clear();
  selectionAnchor = {ci, -1};
}

void ElementSelection::selectSingleElement(int ci, int ei) {
  if (ei < 0) {
    selectComposition(ci);
    return;
  }
  primaryCompIdx = ci;
  primaryElemIdx = ei;
  selectedElements = {{ci, ei}};
  selectionAnchor = {ci, ei};
}

void ElementSelection::setSelection(const std::vector<iota::model::ElementRef>& refs, int fallbackComp) {
  selectedElements.clear();
  for (const auto& r : refs) {
    if (r.compIdx >= 0 && r.elemIdx >= 0) {
      selectedElements.push_back(r);
    }
  }
  std::sort(selectedElements.begin(), selectedElements.end());
  selectedElements.erase(std::unique(selectedElements.begin(), selectedElements.end()),
                         selectedElements.end());
  if (selectedElements.empty()) {
    selectComposition(fallbackComp);
  } else {
    primaryCompIdx = selectedElements.front().compIdx;
    primaryElemIdx = selectedElements.front().elemIdx;
    selectionAnchor = selectedElements.front();
  }
}

bool ElementSelection::isElementSelected(int ci, int ei) const noexcept {
  for (const auto& r : selectedElements) {
    if (r.compIdx == ci && r.elemIdx == ei) return true;
  }
  return false;
}

bool ElementSelection::allSelectedInSameComp(int* outCompIdx) const noexcept {
  if (selectedElements.empty()) return false;
  const int comp = selectedElements.front().compIdx;
  for (const auto& r : selectedElements) {
    if (r.compIdx != comp) return false;
  }
  if (outCompIdx) *outCompIdx = comp;
  return true;
}

void ElementSelection::clampToProject(const iota::model::Project& project) {
  const int nComps = static_cast<int>(project.compositions.size());
  if (nComps <= 0) {
    primaryCompIdx = -1;
    primaryElemIdx = -1;
    selectedElements.clear();
    selectionAnchor = {-1, -1};
    return;
  }

  selectedElements.erase(
      std::remove_if(selectedElements.begin(), selectedElements.end(),
                     [&](const iota::model::ElementRef& r) {
                       return r.compIdx < 0 || r.compIdx >= nComps || r.elemIdx < 0 ||
                              r.elemIdx >= static_cast<int>(
                                               project.compositions[static_cast<size_t>(r.compIdx)].elements.size());
                     }),
      selectedElements.end());

  primaryCompIdx = std::clamp(primaryCompIdx, 0, nComps - 1);
  const int primaryCompSize =
      static_cast<int>(project.compositions[static_cast<size_t>(primaryCompIdx)].elements.size());

  if (!selectedElements.empty()) {
    if (!isElementSelected(primaryCompIdx, primaryElemIdx)) {
      primaryCompIdx = selectedElements.front().compIdx;
      primaryElemIdx = selectedElements.front().elemIdx;
    }
  } else if (primaryElemIdx >= 0) {
    if (primaryCompSize <= 0) {
      primaryElemIdx = -1;
    } else {
      primaryElemIdx = std::clamp(primaryElemIdx, 0, primaryCompSize - 1);
      selectedElements.push_back({primaryCompIdx, primaryElemIdx});
    }
  }

  if (selectionAnchor.compIdx < 0 || selectionAnchor.compIdx >= nComps ||
      selectionAnchor.elemIdx >=
          static_cast<int>(project.compositions[static_cast<size_t>(selectionAnchor.compIdx)].elements.size())) {
    selectionAnchor = {primaryCompIdx, primaryElemIdx};
  }
}

bool KeyframeSelection::isKeySelected(int trackIdx, int keyIdx) const noexcept {
  for (const auto& s : selectedKeys) {
    if (s.trackIdx == trackIdx && s.keyIdx == keyIdx) return true;
  }
  return false;
}

void KeyframeSelection::syncPrimaryKeyFromSelection() noexcept {
  if (selectedKeys.empty()) {
    selTrackIdx = -1;
    selKeyIdx = -1;
  } else {
    selTrackIdx = selectedKeys.back().trackIdx;
    selKeyIdx = selectedKeys.back().keyIdx;
  }
}

void KeyframeSelection::selectSingleKey(int trackIdx, int keyIdx) {
  selectedKeys.clear();
  if (trackIdx >= 0 && keyIdx >= 0) {
    selectedKeys.push_back({trackIdx, keyIdx});
  }
  syncPrimaryKeyFromSelection();
}

void KeyframeSelection::clearKeySelection() noexcept {
  selectedKeys.clear();
  selTrackIdx = -1;
  selKeyIdx = -1;
}

void KeyframeSelection::clampToProject(const iota::model::Project& project) {
  const int nTracks = static_cast<int>(project.desktopTracks.size());
  selectedKeys.erase(
      std::remove_if(selectedKeys.begin(), selectedKeys.end(),
                     [&](const SelectedKeyRef& k) {
                       return k.trackIdx < 0 || k.trackIdx >= nTracks || k.keyIdx < 0 ||
                              k.keyIdx >= static_cast<int>(
                                              project.desktopTracks[static_cast<size_t>(k.trackIdx)].keyframes.size());
                     }),
      selectedKeys.end());
  syncPrimaryKeyFromSelection();
}

int ViewportTargetState::resolveCompositionIndex(const iota::model::Project& project,
                                                 int fallbackActiveCompIdx) {
  if (project.compositions.empty()) {
    viewportCompLocked = false;
    viewportCompId.clear();
    return -1;
  }
  const int nComps = static_cast<int>(project.compositions.size());
  if (viewportCompLocked) {
    const int pinnedIdx = iota::model::findCompositionIndexById(project, viewportCompId);
    if (pinnedIdx >= 0) {
      return pinnedIdx;
    }
    viewportCompLocked = false;
  }
  const int clampedIdx = std::clamp(fallbackActiveCompIdx, 0, nComps - 1);
  viewportCompId = project.compositions[static_cast<size_t>(clampedIdx)].id;
  return clampedIdx;
}

}  // namespace iota::editor_core
