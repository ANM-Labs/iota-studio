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

#include "iota/editor_core/document_store.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/preset_io/preset_io.hpp"
#include "iota/preset_io/project_manager.hpp"

#include <algorithm>
#include <utility>
#include <variant>

namespace iota::editor_core {

DocumentStore::DocumentStore(size_t maxUndoEntries) : undoStack_(maxUndoEntries) {
  undoStack_.clear(project_);
}

void DocumentStore::setOnChange(ChangeCallback cb) {
  onChange_ = std::move(cb);
}

void DocumentStore::setCurrentPath(std::filesystem::path path) {
  currentPath_ = std::move(path);
}

void DocumentStore::setDirty(bool dirty) {
  const bool changed = (dirty_ != dirty);
  dirty_ = dirty;
  if (changed) {
    notify(DocumentChangeInfo{false, false, true, {}});
  }
}

void DocumentStore::resetProject(iota::model::Project project,
                                 std::filesystem::path path,
                                 bool markDirty) {
  const bool dirtyChanged = (dirty_ != markDirty);
  project_ = std::move(project);
  currentPath_ = std::move(path);
  dirty_ = markDirty;
  undoStack_.clear(project_);
  notify(DocumentChangeInfo{true, true, dirtyChanged, {}});
}

void DocumentStore::commitSnapshot(std::string label) {
  const bool dirtyChanged = !dirty_;
  undoStack_.pushSnapshot(label, project_);
  dirty_ = true;
  notify(DocumentChangeInfo{false, false, dirtyChanged, std::move(label)});
}

UndoRedoResult DocumentStore::undo() {
  UndoRedoResult out;
  if (!undoStack_.canUndo()) {
    return out;
  }
  const std::string desc = undoStack_.undoDescription();
  if (const auto* snap = undoStack_.undo()) {
    const bool assetsChanged = !iota::model::localAssetsEqual(project_.localAssets, snap->localAssets);
    const bool dirtyChanged = !dirty_;
    project_ = *snap;
    dirty_ = true;
    out.applied = true;
    out.assetsChanged = assetsChanged;
    out.description = desc;
    notify(DocumentChangeInfo{false, assetsChanged, dirtyChanged, desc});
  }
  return out;
}

UndoRedoResult DocumentStore::redo() {
  UndoRedoResult out;
  if (!undoStack_.canRedo()) {
    return out;
  }
  const std::string desc = undoStack_.redoDescription();
  if (const auto* snap = undoStack_.redo()) {
    const bool assetsChanged = !iota::model::localAssetsEqual(project_.localAssets, snap->localAssets);
    const bool dirtyChanged = !dirty_;
    project_ = *snap;
    dirty_ = true;
    out.applied = true;
    out.assetsChanged = assetsChanged;
    out.description = desc;
    notify(DocumentChangeInfo{false, assetsChanged, dirtyChanged, desc});
  }
  return out;
}

bool DocumentStore::loadFromFile(const std::filesystem::path& path, std::string* outError) {
  auto loaded = iota::preset_io::loadProjectFromFile(path, outError);
  if (!loaded) {
    return false;
  }
  if (loaded->metadata.name.empty() || loaded->metadata.name == "Untitled Project") {
    loaded->metadata.name = iota::core::pathStemUtf8(path);
  }
  resetProject(std::move(*loaded), path, false);
  return true;
}

bool DocumentStore::saveToFile(const std::filesystem::path& path,
                               int previewWidth,
                               int previewHeight,
                               int targetFps,
                               std::string* outError) {
  const std::filesystem::path target = path.empty() ? currentPath_ : path;
  if (target.empty()) {
    if (outError) {
      *outError = "No target project path provided.";
    }
    return false;
  }

  project_.metadata.previewWidth = std::max(64, previewWidth);
  project_.metadata.previewHeight = std::max(64, previewHeight);
  project_.metadata.targetFps = std::clamp(targetFps, 15, 240);
  if (!project_.metadata.audioPath.empty()) {
    project_.metadata.audioPath =
        iota::preset_io::makePortableAudioPath(project_.metadata.audioPath, target);
  }
  convertExternalVideoPathsToPortable(project_, target);
  if (project_.metadata.name.empty() || project_.metadata.name == "Untitled Project") {
    project_.metadata.name = iota::core::pathStemUtf8(target);
  }

  if (!iota::preset_io::saveProjectAutoFormat(project_, target, outError)) {
    return false;
  }
  const bool dirtyChanged = dirty_;
  currentPath_ = target;
  dirty_ = false;
  notify(DocumentChangeInfo{false, false, dirtyChanged, {}});
  return true;
}

void DocumentStore::convertExternalVideoPathsToPortable(iota::model::Project& proj,
                                                        const std::filesystem::path& projectPath) {
  for (auto& comp : proj.compositions) {
    for (auto& el : comp.elements) {
      if (el.type != iota::model::ElementType::Video) continue;
      if (auto* ep = el.props.find("videoPath")) {
        if (const auto* sv = std::get_if<std::string>(&ep->value)) {
          if (!sv->empty() && sv->rfind("local:", 0) != 0) {
            ep->value = iota::core::makePortableMediaPath(*sv, projectPath);
          }
        }
      }
    }
  }
}

void DocumentStore::notify(const DocumentChangeInfo& info) {
  if (onChange_) {
    onChange_(info);
  }
}

}  // namespace iota::editor_core
