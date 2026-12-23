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

#include "iota/editor_core/clipboard_service.hpp"

#include "iota/preset_io/preset_io.hpp"

namespace iota::editor_core {

void ClipboardService::setHierarchyClipboard(iota::model::HierarchyClipboard clip, ISystemClipboard* sys) {
  hierarchyClipboard_ = std::move(clip);
  lastProbeTimeSec_ = -10.0;
  cachedSystemValid_ = (hierarchyClipboard_.kind != iota::model::HierarchyClipboard::Kind::Empty);
  if (sys != nullptr && hierarchyClipboard_.kind != iota::model::HierarchyClipboard::Kind::Empty) {
    const std::string jsonTxt = iota::preset_io::serializeHierarchyClipboardToJson(hierarchyClipboard_);
    if (!jsonTxt.empty()) {
      sys->writeText(jsonTxt);
    }
  }
}

bool ClipboardService::hasHierarchyClipboard(const ISystemClipboard* sys,
                                             double nowSec,
                                             bool forceRefresh) const {
  if (hierarchyClipboard_.kind != iota::model::HierarchyClipboard::Kind::Empty) {
    return true;
  }
  if (sys == nullptr) {
    return false;
  }
  if (forceRefresh || (nowSec - lastProbeTimeSec_) >= 0.75 || nowSec < lastProbeTimeSec_) {
    lastProbeTimeSec_ = nowSec;
    cachedSystemValid_ = false;
    const std::string txt = sys->readText();
    if (!txt.empty()) {
      cachedSystemValid_ = iota::preset_io::parseHierarchyClipboardFromJson(txt).has_value();
    }
  }
  return cachedSystemValid_;
}

iota::model::HierarchyClipboard ClipboardService::resolveHierarchyClipboard(
    const ISystemClipboard* sys) const {
  if (sys != nullptr) {
    const std::string txt = sys->readText();
    if (!txt.empty()) {
      if (auto parsed = iota::preset_io::parseHierarchyClipboardFromJson(txt)) {
        return std::move(*parsed);
      }
    }
  }
  return hierarchyClipboard_;
}

}  // namespace iota::editor_core
