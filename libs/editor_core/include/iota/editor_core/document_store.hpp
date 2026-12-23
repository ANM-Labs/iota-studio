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

#include "iota/model/command_stack.hpp"
#include "iota/model/scene.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>

namespace iota::editor_core {

struct UndoRedoResult {
  bool applied = false;
  bool assetsChanged = false;
  std::string description;
};

struct DocumentChangeInfo {
  bool replaced = false;
  bool assetsChanged = false;
  bool dirtyChanged = false;
  std::string label;
};

/// UI-independent owner of the active Project, CommandStack undo history, file path, and dirty state.
class DocumentStore {
 public:
  using ChangeCallback = std::function<void(const DocumentChangeInfo&)>;

  explicit DocumentStore(size_t maxUndoEntries = 100);

  DocumentStore(const DocumentStore&) = delete;
  DocumentStore& operator=(const DocumentStore&) = delete;

  [[nodiscard]] iota::model::Project& project() noexcept { return project_; }
  [[nodiscard]] const iota::model::Project& project() const noexcept { return project_; }

  [[nodiscard]] iota::model::CommandStack& undoStack() noexcept { return undoStack_; }
  [[nodiscard]] const iota::model::CommandStack& undoStack() const noexcept { return undoStack_; }

  [[nodiscard]] const std::filesystem::path& currentPath() const noexcept { return currentPath_; }
  [[nodiscard]] bool isDirty() const noexcept { return dirty_; }

  void setOnChange(ChangeCallback cb);
  void setCurrentPath(std::filesystem::path path);
  void setDirty(bool dirty);

  void resetProject(iota::model::Project project,
                    std::filesystem::path path = {},
                    bool markDirty = false);

  void commitSnapshot(std::string label);

  UndoRedoResult undo();
  UndoRedoResult redo();

  bool loadFromFile(const std::filesystem::path& path, std::string* outError = nullptr);

  bool saveToFile(const std::filesystem::path& path,
                  int previewWidth,
                  int previewHeight,
                  int targetFps,
                  std::string* outError = nullptr);

  static void convertExternalVideoPathsToPortable(iota::model::Project& proj,
                                                  const std::filesystem::path& projectPath);

 private:
  void notify(const DocumentChangeInfo& info);

  iota::model::Project project_;
  iota::model::CommandStack undoStack_;
  std::filesystem::path currentPath_;
  bool dirty_ = false;
  ChangeCallback onChange_;
};

}  // namespace iota::editor_core
