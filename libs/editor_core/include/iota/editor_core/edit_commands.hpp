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

#include "iota/editor_core/clipboard_service.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/model/keyframes.hpp"
#include "iota/model/scene.hpp"

#include <optional>
#include <string>

namespace iota::editor_core {

struct EditResult {
  bool mutated = false;
  bool selectionChanged = false;
  std::string undoLabel;
  std::string statusMessage;
};

namespace edits {

EditResult copySelection(const iota::model::Project& project,
                         const ElementSelection& selection,
                         ClipboardService& clipboard,
                         ISystemClipboard* sys = nullptr);

EditResult cutSelection(iota::model::Project& project,
                        ElementSelection& selection,
                        ClipboardService& clipboard,
                        ISystemClipboard* sys = nullptr);

EditResult pasteHierarchyClipboard(iota::model::Project& project,
                                   ElementSelection& selection,
                                   const ClipboardService& clipboard,
                                   const ISystemClipboard* sys = nullptr);

EditResult duplicateSelection(iota::model::Project& project,
                              ElementSelection& selection);

EditResult deleteSelection(iota::model::Project& project,
                           ElementSelection& selection);

EditResult precomposeSelection(iota::model::Project& project,
                               ElementSelection& selection);

EditResult nudgeSelection(iota::model::Project& project,
                          ElementSelection& selection,
                          int delta,
                          bool toBoundary);

EditResult splitSelectedLayers(iota::model::Project& project,
                               ElementSelection& selection,
                               int activeCompIdx,
                               double globalTimeSec);

EditResult trimOrAlignSelectedLayers(iota::model::Project& project,
                                     const ElementSelection& selection,
                                     int activeCompIdx,
                                     double globalTimeSec,
                                     bool isOut,
                                     bool alignInsteadOfTrim);

EditResult copyKeyframes(const iota::model::Project& project,
                         const KeyframeSelection& keySelection,
                         ClipboardService& clipboard);

EditResult pasteKeyframes(iota::model::Project& project,
                          const ElementSelection& elemSelection,
                          KeyframeSelection& keySelection,
                          const ClipboardService& clipboard,
                          int activeCompIdx,
                          double globalTimeSec,
                          int targetFps,
                          int* outDstCompIdx = nullptr,
                          int* outDstElemIdx = nullptr);

EditResult deleteKeyframes(iota::model::Project& project,
                           KeyframeSelection& keySelection);

EditResult applyEasyEase(iota::model::Project& project,
                         const KeyframeSelection& keySelection,
                         iota::model::KeyframeEasing easing);

[[nodiscard]] std::optional<double> findAdjacentKeyframeGlobalTime(
    const iota::model::Project& project,
    const ElementSelection& elemSelection,
    int activeCompIdx,
    double globalTimeSec,
    int targetFps,
    bool next);

EditResult setWorkAreaBound(iota::model::Project& project,
                            bool isEnd,
                            double globalTimeSec,
                            double fallbackDurationSec);

EditResult addTimelineMarker(iota::model::Project& project,
                             double globalTimeSec,
                             std::string label = {});

}  // namespace edits

}  // namespace iota::editor_core
