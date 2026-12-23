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
#include "iota/model/keyframes.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace iota::editor_core {

/// Minimal UI-independent bridge for reading/writing plain text on the OS clipboard.
class ISystemClipboard {
 public:
  virtual ~ISystemClipboard() = default;
  [[nodiscard]] virtual std::string readText() const = 0;
  virtual void writeText(std::string_view text) = 0;
};

struct CopiedKeyframeItem {
  std::string propertyPath;
  iota::model::KeyframeValueType valueType = iota::model::KeyframeValueType::Float;
  double relTimeSec = 0.0;
  iota::model::Keyframe keyframe;
};

struct KeyframeClipboard {
  std::vector<CopiedKeyframeItem> items;
};

/// Owns internal Hierarchy & Keyframe clipboards and synchronizes Hierarchy payloads with ISystemClipboard.
class ClipboardService {
 public:
  void setHierarchyClipboard(iota::model::HierarchyClipboard clip, ISystemClipboard* sys = nullptr);

  [[nodiscard]] bool hasHierarchyClipboard(const ISystemClipboard* sys,
                                           double nowSec,
                                           bool forceRefresh = false) const;

  [[nodiscard]] iota::model::HierarchyClipboard resolveHierarchyClipboard(
      const ISystemClipboard* sys) const;

  [[nodiscard]] const iota::model::HierarchyClipboard& hierarchyClipboard() const noexcept {
    return hierarchyClipboard_;
  }

  [[nodiscard]] KeyframeClipboard& keyframeClipboard() noexcept { return keyframeClipboard_; }
  [[nodiscard]] const KeyframeClipboard& keyframeClipboard() const noexcept { return keyframeClipboard_; }
  [[nodiscard]] bool hasKeyframes() const noexcept { return !keyframeClipboard_.items.empty(); }

 private:
  iota::model::HierarchyClipboard hierarchyClipboard_;
  KeyframeClipboard keyframeClipboard_;
  mutable bool cachedSystemValid_ = false;
  mutable double lastProbeTimeSec_ = -10.0;
};

}  // namespace iota::editor_core
