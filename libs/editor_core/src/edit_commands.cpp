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

#include "iota/editor_core/edit_commands.hpp"

#include <algorithm>
#include <map>
#include <vector>

namespace iota::editor_core::edits {

namespace {

std::vector<iota::model::ElementRef> filterUnlockedElements(
    const iota::model::Project& project,
    const std::vector<iota::model::ElementRef>& refs) {
  std::vector<iota::model::ElementRef> unlocked;
  for (const auto& r : refs) {
    if (r.compIdx >= 0 && r.compIdx < static_cast<int>(project.compositions.size())) {
      const auto& elems = project.compositions[static_cast<size_t>(r.compIdx)].elements;
      if (r.elemIdx >= 0 && r.elemIdx < static_cast<int>(elems.size()) &&
          !elems[static_cast<size_t>(r.elemIdx)].props.getBool("locked", false)) {
        unlocked.push_back(r);
      }
    }
  }
  return unlocked;
}

}  // namespace

EditResult copySelection(const iota::model::Project& project,
                         const ElementSelection& selection,
                         ClipboardService& clipboard,
                         ISystemClipboard* sys) {
  EditResult res;
  iota::model::HierarchyClipboard clip;
  if (!selection.selectedElements.empty()) {
    clip = iota::model::copyElements(project, selection.selectedElements);
    if (clip.kind != iota::model::HierarchyClipboard::Kind::Empty) {
      res.statusMessage = "Copied " + std::to_string(clip.elements.size()) + " layer(s)";
    }
  } else if (selection.primaryCompIdx >= 0 &&
             selection.primaryCompIdx < static_cast<int>(project.compositions.size())) {
    clip = iota::model::copyComposition(project, selection.primaryCompIdx);
    if (clip.kind != iota::model::HierarchyClipboard::Kind::Empty) {
      res.statusMessage = "Copied Composition " + std::to_string(selection.primaryCompIdx);
    }
  }
  if (clip.kind == iota::model::HierarchyClipboard::Kind::Empty) {
    return res;
  }
  clipboard.setHierarchyClipboard(std::move(clip), sys);
  return res;
}

EditResult cutSelection(iota::model::Project& project,
                        ElementSelection& selection,
                        ClipboardService& clipboard,
                        ISystemClipboard* sys) {
  EditResult res;
  if (selection.selectedElements.empty()) {
    return res;
  }
  const auto unlocked = filterUnlockedElements(project, selection.selectedElements);
  if (unlocked.empty()) {
    res.statusMessage = "Layer is locked (unlock in Timeline Switches to edit)";
    return res;
  }
  std::optional<iota::model::ElementRef> fallbackSel;
  auto clip = iota::model::cutElements(project, unlocked, &fallbackSel);
  if (clip.kind == iota::model::HierarchyClipboard::Kind::Empty) {
    return res;
  }
  const size_t nCut = clip.elements.size();
  clipboard.setHierarchyClipboard(std::move(clip), sys);
  if (fallbackSel.has_value()) {
    selection.selectSingleElement(fallbackSel->compIdx, fallbackSel->elemIdx);
  } else {
    selection.clampToProject(project);
  }
  res.mutated = true;
  res.selectionChanged = true;
  res.undoLabel = (nCut == 1) ? "Cut Layer" : "Cut Layers";
  res.statusMessage = "Cut " + std::to_string(nCut) + " layer(s)";
  return res;
}

EditResult pasteHierarchyClipboard(iota::model::Project& project,
                                   ElementSelection& selection,
                                   const ClipboardService& clipboard,
                                   const ISystemClipboard* sys) {
  EditResult res;
  const iota::model::HierarchyClipboard effective = clipboard.resolveHierarchyClipboard(sys);
  if (effective.kind == iota::model::HierarchyClipboard::Kind::Empty || project.compositions.empty()) {
    return res;
  }
  const int dstComp = std::clamp(selection.primaryCompIdx, 0,
                                 static_cast<int>(project.compositions.size()) - 1);
  int insertAt = -1;
  if (effective.kind == iota::model::HierarchyClipboard::Kind::Elements && selection.primaryElemIdx >= 0) {
    insertAt = selection.primaryElemIdx + 1;
  }
  const auto pasted = iota::model::pasteClipboard(project, effective, dstComp, insertAt, false);
  if (pasted.empty()) {
    return res;
  }
  if (effective.kind == iota::model::HierarchyClipboard::Kind::Composition) {
    selection.selectComposition(pasted.front().compIdx);
    res.undoLabel = "Paste Composition";
    res.statusMessage = "Pasted Composition " + std::to_string(pasted.front().compIdx);
  } else {
    selection.setSelection(pasted, dstComp);
    res.undoLabel = (pasted.size() == 1) ? "Paste Layer" : "Paste Layers";
    res.statusMessage = "Pasted " + std::to_string(pasted.size()) + " layer(s)";
  }
  res.mutated = true;
  res.selectionChanged = true;
  return res;
}

EditResult duplicateSelection(iota::model::Project& project,
                              ElementSelection& selection) {
  EditResult res;
  if (!selection.selectedElements.empty()) {
    const auto dups = iota::model::duplicateElements(project, selection.selectedElements);
    if (!dups.empty()) {
      selection.setSelection(dups, selection.primaryCompIdx);
      res.mutated = true;
      res.selectionChanged = true;
      res.undoLabel = (dups.size() == 1) ? "Duplicate Layer" : "Duplicate Layers";
      res.statusMessage = "Duplicated " + std::to_string(dups.size()) + " layer(s)";
    }
  } else if (selection.primaryCompIdx >= 0 &&
             selection.primaryCompIdx < static_cast<int>(project.compositions.size())) {
    const int newCompIdx = iota::model::duplicateComposition(project, selection.primaryCompIdx);
    if (newCompIdx >= 0) {
      selection.selectComposition(newCompIdx);
      res.mutated = true;
      res.selectionChanged = true;
      res.undoLabel = "Duplicate Composition";
      res.statusMessage = "Duplicated Composition [" + std::to_string(newCompIdx) + "]";
    }
  }
  return res;
}

EditResult deleteSelection(iota::model::Project& project,
                           ElementSelection& selection) {
  EditResult res;
  if (!selection.selectedElements.empty()) {
    const auto unlocked = filterUnlockedElements(project, selection.selectedElements);
    if (unlocked.empty()) {
      res.statusMessage = "Layer is locked (unlock in Timeline Switches to edit)";
      return res;
    }
    const size_t nDel = unlocked.size();
    if (const auto fallback = iota::model::deleteElements(project, unlocked)) {
      selection.selectSingleElement(fallback->compIdx, fallback->elemIdx);
      res.mutated = true;
      res.selectionChanged = true;
      res.undoLabel = (nDel == 1) ? "Delete Layer" : "Delete Layers";
      res.statusMessage = "Deleted " + std::to_string(nDel) + " layer(s)";
    }
  } else if (selection.primaryCompIdx > 0 &&
             selection.primaryCompIdx < static_cast<int>(project.compositions.size())) {
    const int deletedIdx = selection.primaryCompIdx;
    if (iota::model::deleteComposition(project, deletedIdx)) {
      selection.selectComposition(std::max(0, deletedIdx - 1));
      res.mutated = true;
      res.selectionChanged = true;
      res.undoLabel = "Delete Composition";
      res.statusMessage = "Deleted Composition " + std::to_string(deletedIdx);
    }
  }
  return res;
}

EditResult precomposeSelection(iota::model::Project& project,
                               ElementSelection& selection) {
  EditResult res;
  int srcComp = -1;
  if (!selection.allSelectedInSameComp(&srcComp) || selection.selectedElements.empty()) {
    return res;
  }
  std::vector<int> indices;
  indices.reserve(selection.selectedElements.size());
  for (const auto& r : selection.selectedElements) {
    indices.push_back(r.elemIdx);
  }
  const auto preRes = iota::model::precomposeElements(project, srcComp, indices);
  if (preRes.newCompIdx >= 0 && preRes.hostLayerRef.elemIdx >= 0) {
    selection.selectSingleElement(preRes.hostLayerRef.compIdx, preRes.hostLayerRef.elemIdx);
    res.mutated = true;
    res.selectionChanged = true;
    res.undoLabel = "Pre-Compose Layers";
    res.statusMessage = "Pre-composed into Composition " + std::to_string(preRes.newCompIdx);
  }
  return res;
}

EditResult nudgeSelection(iota::model::Project& project,
                          ElementSelection& selection,
                          int delta,
                          bool toBoundary) {
  EditResult res;
  if (selection.selectedElements.empty()) {
    return res;
  }
  const auto moved = toBoundary
                         ? iota::model::moveElementsToBoundary(project, selection.selectedElements, delta < 0)
                         : iota::model::nudgeElements(project, selection.selectedElements, delta);
  if (!moved.empty() && moved != selection.selectedElements) {
    selection.setSelection(moved, selection.primaryCompIdx);
    res.mutated = true;
    res.selectionChanged = true;
    res.undoLabel = toBoundary ? (delta > 0 ? "Move Layer to Top" : "Move Layer to Bottom")
                               : (delta > 0 ? "Move Layer Up" : "Move Layer Down");
  }
  return res;
}

EditResult splitSelectedLayers(iota::model::Project& project,
                               ElementSelection& selection,
                               int activeCompIdx,
                               double globalTimeSec) {
  EditResult res;
  if (project.compositions.empty()) {
    return res;
  }
  const int ci = std::clamp(activeCompIdx, 0, static_cast<int>(project.compositions.size()) - 1);
  const double compStartSec = std::max(
      0.0, static_cast<double>(project.compositions[static_cast<size_t>(ci)].props.getFloat("startOffsetSec", 0.0f)));
  const double compLocalPosSec = std::max(0.0, globalTimeSec - compStartSec);

  std::vector<iota::model::ElementRef> rawSources = selection.selectedElements;
  if (rawSources.empty() && selection.primaryElemIdx >= 0) {
    rawSources.push_back({selection.primaryCompIdx, selection.primaryElemIdx});
  }
  const auto sources = filterUnlockedElements(project, rawSources);
  if (sources.empty() && !rawSources.empty()) {
    res.statusMessage = "Layer is locked (unlock in Timeline Switches to edit)";
    return res;
  }
  const auto created = iota::model::splitElementsAtTime(project, sources, compLocalPosSec);
  if (!created.empty()) {
    selection.setSelection(created, created.front().compIdx);
    res.mutated = true;
    res.selectionChanged = true;
    res.undoLabel = (created.size() == 1) ? "Split Layer" : "Split Layers";
    res.statusMessage = "Split " + std::to_string(created.size()) + " layer(s)";
  } else {
    res.statusMessage = "Move playhead inside a trimmable layer to split";
  }
  return res;
}

EditResult trimOrAlignSelectedLayers(iota::model::Project& project,
                                     const ElementSelection& selection,
                                     int activeCompIdx,
                                     double globalTimeSec,
                                     bool isOut,
                                     bool alignInsteadOfTrim) {
  EditResult res;
  if (project.compositions.empty()) {
    return res;
  }
  const int ci = std::clamp(activeCompIdx, 0, static_cast<int>(project.compositions.size()) - 1);
  auto& comp = project.compositions[static_cast<size_t>(ci)];
  const int nElems = static_cast<int>(comp.elements.size());
  const double compStartSec = std::max(0.0, static_cast<double>(comp.props.getFloat("startOffsetSec", 0.0f)));
  const double playLocal = std::max(0.0, globalTimeSec - compStartSec);
  const float playF = static_cast<float>(playLocal);

  std::vector<int> targets;
  for (const auto& r : selection.selectedElements) {
    if (r.compIdx == ci && r.elemIdx >= 0 && r.elemIdx < nElems) targets.push_back(r.elemIdx);
  }
  if (targets.empty() && selection.primaryCompIdx == ci && selection.primaryElemIdx >= 0 &&
      selection.primaryElemIdx < nElems) {
    targets.push_back(selection.primaryElemIdx);
  }

  bool changed = false;
  bool sawLocked = false;
  for (int ei : targets) {
    auto& el = comp.elements[static_cast<size_t>(ei)];
    if (el.props.getBool("locked", false)) {
      sawLocked = true;
      continue;
    }
    if (!iota::model::elementSupportsTimelineTrim(el.type)) continue;
    const float curIn = std::max(0.0f, el.props.getFloat("inPointSec", 0.0f));
    const float curOut = el.props.getFloat("outPointSec", -1.0f);
    if (!alignInsteadOfTrim) {
      if (!isOut) {
        const float newIn = (curOut >= 0.0f) ? std::min(playF, std::max(0.0f, curOut - 0.05f)) : playF;
        el.props.setFloat("inPointSec", newIn, 0.0f, 3600.0f, "9_timeline");
        changed = true;
      } else {
        const float newOut = std::max(curIn + 0.05f, playF);
        el.props.setFloat("outPointSec", newOut, -1.0f, 3600.0f, "9_timeline");
        changed = true;
      }
    } else {
      if (!isOut) {
        const double shift = playLocal - static_cast<double>(curIn);
        el.props.setFloat("inPointSec", playF, 0.0f, 3600.0f, "9_timeline");
        if (curOut >= 0.0f) {
          el.props.setFloat("outPointSec", std::max(playF + 0.05f, curOut + static_cast<float>(shift)),
                            -1.0f, 3600.0f, "9_timeline");
        }
        iota::model::shiftLayerKeyframes(project.desktopTracks, ci, ei, shift);
        changed = true;
      } else if (curOut >= 0.0f) {
        const double shift = playLocal - static_cast<double>(curOut);
        const float nextIn = std::max(0.0f, curIn + static_cast<float>(shift));
        el.props.setFloat("inPointSec", nextIn, 0.0f, 3600.0f, "9_timeline");
        el.props.setFloat("outPointSec", std::max(nextIn + 0.05f, playF), -1.0f, 3600.0f, "9_timeline");
        iota::model::shiftLayerKeyframes(project.desktopTracks, ci, ei, shift);
        changed = true;
      }
    }
  }
  if (changed) {
    res.mutated = true;
    res.undoLabel = alignInsteadOfTrim ? (isOut ? "Align Layer Out-Point" : "Align Layer In-Point")
                                       : (isOut ? "Trim Layer Out-Point" : "Trim Layer In-Point");
  } else if (sawLocked) {
    res.statusMessage = "Layer is locked (unlock in Timeline Switches to edit)";
  }
  return res;
}

EditResult copyKeyframes(const iota::model::Project& project,
                         const KeyframeSelection& keySelection,
                         ClipboardService& clipboard) {
  EditResult res;
  if (keySelection.selectedKeys.empty()) {
    return res;
  }
  double minT = 1e12;
  std::vector<CopiedKeyframeItem> items;
  for (const auto& s : keySelection.selectedKeys) {
    if (s.trackIdx < 0 || s.trackIdx >= static_cast<int>(project.desktopTracks.size())) continue;
    const auto& tr = project.desktopTracks[static_cast<size_t>(s.trackIdx)];
    if (s.keyIdx < 0 || s.keyIdx >= static_cast<int>(tr.keyframes.size())) continue;
    const auto& kf = tr.keyframes[static_cast<size_t>(s.keyIdx)];
    minT = std::min(minT, kf.timeSec);
    items.push_back({tr.propertyPath, tr.valueType, kf.timeSec, kf});
  }
  if (items.empty()) {
    return res;
  }
  for (auto& item : items) {
    item.relTimeSec = std::max(0.0, item.relTimeSec - minT);
  }
  std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
    return a.relTimeSec < b.relTimeSec;
  });
  clipboard.keyframeClipboard().items = std::move(items);
  res.statusMessage = "Copied " + std::to_string(clipboard.keyframeClipboard().items.size()) + " keyframe(s)";
  return res;
}

EditResult pasteKeyframes(iota::model::Project& project,
                          const ElementSelection& elemSelection,
                          KeyframeSelection& keySelection,
                          const ClipboardService& clipboard,
                          int activeCompIdx,
                          double globalTimeSec,
                          int targetFps,
                          int* outDstCompIdx,
                          int* outDstElemIdx) {
  EditResult res;
  if (!clipboard.hasKeyframes() || project.compositions.empty()) {
    return res;
  }
  const int dstCompIdx = std::clamp(activeCompIdx, 0, static_cast<int>(project.compositions.size()) - 1);
  const auto& comp = project.compositions[static_cast<size_t>(dstCompIdx)];
  const int dstElemIdx = (elemSelection.primaryCompIdx == dstCompIdx && elemSelection.primaryElemIdx >= 0 &&
                          elemSelection.primaryElemIdx < static_cast<int>(comp.elements.size()))
                             ? elemSelection.primaryElemIdx
                             : -1;
  const double compStartSec = std::max(
      0.0, static_cast<double>(comp.props.getFloat("startOffsetSec", 0.0f)));
  const double playLocal = std::max(0.0, globalTimeSec - compStartSec);
  const double tol = iota::model::keyframeTimeToleranceForFps(static_cast<double>(std::max(1, targetFps)));

  struct PastedRef {
    std::string propPath;
    double timeSec = 0.0;
  };
  const auto& items = clipboard.keyframeClipboard().items;
  std::vector<PastedRef> pastedRefs;
  pastedRefs.reserve(items.size());

  for (const auto& item : items) {
    iota::model::Keyframe kf = item.keyframe;
    kf.timeSec = std::max(0.0, playLocal + item.relTimeSec);
    if (auto* existingTr = iota::model::findKeyframeTrackMut(
            project.desktopTracks, dstCompIdx, dstElemIdx, item.propertyPath)) {
      const int hit = iota::model::findKeyframeIndexAtTime(*existingTr, kf.timeSec, tol);
      if (hit >= 0) {
        kf.timeSec = existingTr->keyframes[static_cast<size_t>(hit)].timeSec;
        existingTr->keyframes[static_cast<size_t>(hit)] = kf;
      } else {
        iota::model::upsertKeyframe(
            project.desktopTracks, dstCompIdx, dstElemIdx, item.propertyPath, item.valueType, kf);
      }
    } else {
      iota::model::upsertKeyframe(
          project.desktopTracks, dstCompIdx, dstElemIdx, item.propertyPath, item.valueType, kf);
    }
    pastedRefs.push_back({item.propertyPath, kf.timeSec});
  }

  keySelection.selectedKeys.clear();
  for (const auto& pr : pastedRefs) {
    if (const auto* tr = iota::model::findKeyframeTrack(
            project.desktopTracks, dstCompIdx, dstElemIdx, pr.propPath)) {
      const int ti = static_cast<int>(tr - project.desktopTracks.data());
      const int ki = iota::model::findKeyframeIndexAtTime(*tr, pr.timeSec, 1e-4);
      if (ki >= 0 && !keySelection.isKeySelected(ti, ki)) {
        keySelection.selectedKeys.push_back({ti, ki});
      }
    }
  }
  keySelection.syncPrimaryKeyFromSelection();
  if (outDstCompIdx) *outDstCompIdx = dstCompIdx;
  if (outDstElemIdx) *outDstElemIdx = dstElemIdx;
  res.mutated = true;
  res.selectionChanged = true;
  res.undoLabel = "Paste Keyframes";
  res.statusMessage = "Pasted " + std::to_string(pastedRefs.size()) + " keyframe(s)";
  return res;
}

EditResult deleteKeyframes(iota::model::Project& project,
                           KeyframeSelection& keySelection) {
  EditResult res;
  if (keySelection.selectedKeys.empty()) {
    return res;
  }
  std::map<int, std::vector<int>> byTrackDesc;
  for (const auto& s : keySelection.selectedKeys) {
    if (s.trackIdx >= 0 && s.trackIdx < static_cast<int>(project.desktopTracks.size())) {
      byTrackDesc[s.trackIdx].push_back(s.keyIdx);
    }
  }
  size_t deletedCount = 0;
  for (auto& [ti, kis] : byTrackDesc) {
    auto& kfs = project.desktopTracks[static_cast<size_t>(ti)].keyframes;
    std::sort(kis.rbegin(), kis.rend());
    kis.erase(std::unique(kis.begin(), kis.end()), kis.end());
    for (int ki : kis) {
      if (ki >= 0 && ki < static_cast<int>(kfs.size())) {
        kfs.erase(kfs.begin() + ki);
        ++deletedCount;
      }
    }
  }
  project.desktopTracks.erase(
      std::remove_if(project.desktopTracks.begin(), project.desktopTracks.end(),
                     [](const iota::model::KeyframeTrack& tr) { return tr.keyframes.empty(); }),
      project.desktopTracks.end());
  keySelection.clearKeySelection();
  if (deletedCount > 0) {
    res.mutated = true;
    res.selectionChanged = true;
    res.undoLabel = (deletedCount == 1) ? "Delete Keyframe" : "Delete Keyframes";
    res.statusMessage = "Deleted " + std::to_string(deletedCount) + " keyframe(s)";
  }
  return res;
}

EditResult applyEasyEase(iota::model::Project& project,
                         const KeyframeSelection& keySelection,
                         iota::model::KeyframeEasing easing) {
  EditResult res;
  if (keySelection.selectedKeys.empty()) {
    return res;
  }
  bool changed = false;
  for (const auto& s : keySelection.selectedKeys) {
    if (s.trackIdx < 0 || s.trackIdx >= static_cast<int>(project.desktopTracks.size())) continue;
    auto& tr = project.desktopTracks[static_cast<size_t>(s.trackIdx)];
    if (s.keyIdx < 0 || s.keyIdx >= static_cast<int>(tr.keyframes.size())) continue;
    iota::model::applyKeyframeEasingPreset(tr, s.keyIdx, easing);
    changed = true;
  }
  if (changed) {
    res.mutated = true;
    res.undoLabel = "Set Easy Ease";
    res.statusMessage = std::string("Keyframe Easing: ") + std::string(iota::model::keyframeEasingToString(easing));
  }
  return res;
}

std::optional<double> findAdjacentKeyframeGlobalTime(
    const iota::model::Project& project,
    const ElementSelection& elemSelection,
    int activeCompIdx,
    double globalTimeSec,
    int targetFps,
    bool next) {
  if (project.compositions.empty()) {
    return std::nullopt;
  }
  const int ci = std::clamp(activeCompIdx, 0, static_cast<int>(project.compositions.size()) - 1);
  const auto& comp = project.compositions[static_cast<size_t>(ci)];
  const double compStartSec = std::max(0.0, static_cast<double>(comp.props.getFloat("startOffsetSec", 0.0f)));
  const double playLocal = std::max(0.0, globalTimeSec - compStartSec);
  const double eps = iota::model::keyframeTimeToleranceForFps(static_cast<double>(std::max(1, targetFps))) * 0.5;

  const int filterElem = (elemSelection.primaryCompIdx == ci && elemSelection.primaryElemIdx >= 0)
                             ? elemSelection.primaryElemIdx
                             : -2;
  auto found = next
                   ? iota::model::findNextKeyframeTime(project.desktopTracks, ci, filterElem, {}, playLocal, eps)
                   : iota::model::findPrevKeyframeTime(project.desktopTracks, ci, filterElem, {}, playLocal, eps);
  if (!found.has_value() && filterElem != -2) {
    found = next
                ? iota::model::findNextKeyframeTime(project.desktopTracks, ci, -2, {}, playLocal, eps)
                : iota::model::findPrevKeyframeTime(project.desktopTracks, ci, -2, {}, playLocal, eps);
  }
  if (!found.has_value()) {
    return std::nullopt;
  }
  return std::max(0.0, *found + compStartSec);
}

EditResult setWorkAreaBound(iota::model::Project& project,
                            bool isEnd,
                            double globalTimeSec,
                            double fallbackDurationSec) {
  EditResult res;
  const double dur = std::max(10.0, fallbackDurationSec);
  if (!isEnd) {
    const double nowSec = std::max(0.0, globalTimeSec);
    const double curEnd = (project.metadata.workAreaEndSec >= 0.0) ? project.metadata.workAreaEndSec : dur;
    project.metadata.workAreaStartSec = std::clamp(nowSec, 0.0, std::max(0.0, curEnd - 0.1));
    if (project.metadata.workAreaEndSec < 0.0) project.metadata.workAreaEndSec = dur;
    res.undoLabel = "Set Work Area Start";
    res.statusMessage = "Work Area Start set";
  } else {
    const double nowSec = std::max(0.1, globalTimeSec);
    const double curStart = (project.metadata.workAreaStartSec >= 0.0) ? project.metadata.workAreaStartSec : 0.0;
    if (project.metadata.workAreaStartSec < 0.0) project.metadata.workAreaStartSec = 0.0;
    project.metadata.workAreaEndSec = std::max(curStart + 0.1, nowSec);
    res.undoLabel = "Set Work Area End";
    res.statusMessage = "Work Area End set";
  }
  res.mutated = true;
  return res;
}

EditResult addTimelineMarker(iota::model::Project& project,
                             double globalTimeSec,
                             std::string label) {
  EditResult res;
  iota::model::TimelineMarker mk;
  mk.timeSec = std::max(0.0, globalTimeSec);
  mk.label = label.empty() ? ("Marker " + std::to_string(project.metadata.markers.size() + 1)) : std::move(label);
  project.metadata.markers.push_back(std::move(mk));
  std::sort(project.metadata.markers.begin(), project.metadata.markers.end(),
            [](const auto& a, const auto& b) { return a.timeSec < b.timeSec; });
  res.mutated = true;
  res.undoLabel = "Add Timeline Marker";
  res.statusMessage = "Added Timeline Marker";
  return res;
}

}  // namespace iota::editor_core::edits
