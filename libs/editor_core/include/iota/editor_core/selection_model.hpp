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

#pragma once

#include "iota/model/hierarchy_ops.hpp"
#include "iota/model/scene.hpp"

#include <string>
#include <vector>

namespace iota::editor_core {

struct SelectedKeyRef {
  int trackIdx = -1;
  int keyIdx = -1;
  bool operator==(const SelectedKeyRef&) const noexcept = default;
};

/// UI-independent composition/layer multi-selection state.
struct ElementSelection {
  int primaryCompIdx = 0;
  int primaryElemIdx = -1;
  std::vector<iota::model::ElementRef> selectedElements;
  iota::model::ElementRef selectionAnchor{};

  void selectComposition(int ci);
  void selectSingleElement(int ci, int ei);
  void setSelection(const std::vector<iota::model::ElementRef>& refs, int fallbackComp = 0);
  [[nodiscard]] bool isElementSelected(int ci, int ei) const noexcept;
  [[nodiscard]] bool allSelectedInSameComp(int* outCompIdx = nullptr) const noexcept;
  void clampToProject(const iota::model::Project& project);
};

/// UI-independent timeline keyframe multi-selection state.
struct KeyframeSelection {
  std::vector<SelectedKeyRef> selectedKeys;
  int selTrackIdx = -1;
  int selKeyIdx = -1;

  [[nodiscard]] bool isKeySelected(int trackIdx, int keyIdx) const noexcept;
  void syncPrimaryKeyFromSelection() noexcept;
  void selectSingleKey(int trackIdx, int keyIdx);
  void clearKeySelection() noexcept;
  void clampToProject(const iota::model::Project& project);
};

/// Tracks which composition the preview viewport displays, supporting AE-style pin lock.
struct ViewportTargetState {
  std::string viewportCompId;
  bool viewportCompLocked = false;

  /// Resolves the active viewport composition index, unpinning safely if the locked comp was removed.
  int resolveCompositionIndex(const iota::model::Project& project, int fallbackActiveCompIdx);
};

}  // namespace iota::editor_core
