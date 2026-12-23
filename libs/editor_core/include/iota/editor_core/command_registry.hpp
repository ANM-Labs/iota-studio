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

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace iota::editor_core {

namespace cmd {
inline constexpr std::string_view kFileNew = "file.new";
inline constexpr std::string_view kFileOpen = "file.open";
inline constexpr std::string_view kFileSave = "file.save";
inline constexpr std::string_view kFileSaveAs = "file.saveAs";

inline constexpr std::string_view kEditUndo = "edit.undo";
inline constexpr std::string_view kEditRedo = "edit.redo";
inline constexpr std::string_view kEditCut = "edit.cut";
inline constexpr std::string_view kEditCopy = "edit.copy";
inline constexpr std::string_view kEditPaste = "edit.paste";
inline constexpr std::string_view kEditDuplicate = "edit.duplicate";
inline constexpr std::string_view kEditDelete = "edit.delete";
inline constexpr std::string_view kEditPrecompose = "edit.precompose";
inline constexpr std::string_view kEditSplitLayer = "edit.splitLayer";
inline constexpr std::string_view kEditNudgeUp = "edit.nudgeUp";
inline constexpr std::string_view kEditNudgeDown = "edit.nudgeDown";
inline constexpr std::string_view kEditMoveTop = "edit.moveTop";
inline constexpr std::string_view kEditMoveBottom = "edit.moveBottom";

inline constexpr std::string_view kTimelineTogglePlay = "timeline.togglePlay";
inline constexpr std::string_view kTimelineStepPrevFrame = "timeline.stepPrevFrame";
inline constexpr std::string_view kTimelineStepNextFrame = "timeline.stepNextFrame";
inline constexpr std::string_view kTimelineStepPrev10Frames = "timeline.stepPrev10Frames";
inline constexpr std::string_view kTimelineStepNext10Frames = "timeline.stepNext10Frames";
inline constexpr std::string_view kTimelineJumpPrevKey = "timeline.jumpPrevKey";
inline constexpr std::string_view kTimelineJumpNextKey = "timeline.jumpNextKey";
inline constexpr std::string_view kTimelineEasyEase = "timeline.easyEase";
inline constexpr std::string_view kTimelineEasyEaseIn = "timeline.easyEaseIn";
inline constexpr std::string_view kTimelineEasyEaseOut = "timeline.easyEaseOut";
inline constexpr std::string_view kTimelineSetWorkAreaStart = "timeline.setWorkAreaStart";
inline constexpr std::string_view kTimelineSetWorkAreaEnd = "timeline.setWorkAreaEnd";
inline constexpr std::string_view kTimelineAddMarker = "timeline.addMarker";
inline constexpr std::string_view kTimelineTrimIn = "timeline.trimIn";
inline constexpr std::string_view kTimelineTrimOut = "timeline.trimOut";
inline constexpr std::string_view kTimelineAlignIn = "timeline.alignIn";
inline constexpr std::string_view kTimelineAlignOut = "timeline.alignOut";

inline constexpr std::string_view kViewToggleDocs = "view.toggleDocs";
inline constexpr std::string_view kViewCyclePerfOverlay = "view.cyclePerfOverlay";
inline constexpr std::string_view kViewToggleTimelineModes = "view.toggleTimelineModes";
}  // namespace cmd

struct CommandDescriptor {
  std::string id;
  std::string label;
  std::string category;
  std::string defaultShortcut;
  std::function<bool()> isEnabled;
  std::function<void()> execute;
};

/// Declarative command table shared by menus, toolbars, shortcuts, and future Command Palette (Ctrl+K).
class CommandRegistry {
 public:
  void registerCommand(CommandDescriptor desc);
  void clear();

  [[nodiscard]] const CommandDescriptor* find(std::string_view id) const noexcept;
  [[nodiscard]] bool canExecute(std::string_view id) const;
  bool execute(std::string_view id) const;

  [[nodiscard]] const std::vector<CommandDescriptor>& all() const noexcept { return commands_; }
  [[nodiscard]] std::vector<const CommandDescriptor*> search(std::string_view query) const;

 private:
  std::vector<CommandDescriptor> commands_;
  std::unordered_map<std::string, size_t> indexById_;
};

}  // namespace iota::editor_core
