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

#include "iota/editor_core/live_bridge_target.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/mcp/working_copy.hpp"
#include "iota/preset_io/preset_io.hpp"
#include "iota/preset_io/project_manager.hpp"

#include <algorithm>
#include <utility>

namespace iota::editor_core {

LiveBridgeTarget::LiveBridgeTarget(DocumentStore& document,
                                   TransportController& transport,
                                   iota::audio::AudioEngine& audio,
                                   ILiveBridgeHost& host) noexcept
    : document_(document), transport_(transport), audio_(audio), host_(host) {}

bool LiveBridgeTarget::loadProject(const std::filesystem::path& path,
                                   std::string* outError,
                                   std::filesystem::path* outWorkingCopyPath) {
  std::string err;
  auto loaded = iota::preset_io::loadProjectFromFile(path, &err);
  if (!loaded) {
    if (outError) *outError = err;
    return false;
  }

  if (loaded->metadata.name.empty() || loaded->metadata.name == "Untitled Project") {
    loaded->metadata.name = iota::core::pathStemUtf8(path);
  }

  std::filesystem::path nextPath = path;
  std::filesystem::path origPath;
  if (!iota::mcp::isMcpWorkingCopyPath(path)) {
    const auto copyPath = iota::mcp::computeMcpWorkingCopyPath(path);
    if (!iota::preset_io::saveProjectAutoFormat(*loaded, copyPath, &err)) {
      if (outError) *outError = "Failed to create MCP working copy: " + err;
      return false;
    }
    origPath = path;
    nextPath = copyPath;
  }

  document_.resetProject(std::move(*loaded), nextPath, false);
  host_.setMcpOriginalProjectPath(origPath);
  host_.setProjectBasePath(nextPath);
  host_.applyProjectMetadata(document_.project().metadata);
  host_.onProjectReplaced();

  if (!document_.project().metadata.audioPath.empty()) {
    if (auto resolvedAudio = iota::preset_io::resolvePortableAudioPath(document_.project().metadata.audioPath, path);
        resolvedAudio && audio_.loadFile(*resolvedAudio)) {
      transport_.resetPlayAccum(0.0);
      audio_.pause();
    }
  }

  host_.recordProjectInLibrary(nextPath);
  host_.updateWindowTitle();
  host_.setStatusMessage("MCP Opened Working Copy: " + iota::core::pathFilenameUtf8(nextPath));
  if (outWorkingCopyPath) {
    *outWorkingCopyPath = nextPath;
  }
  return true;
}

bool LiveBridgeTarget::createNewProject(iota::model::Project project,
                                        const std::string& undoLabel) {
  document_.resetProject(std::move(project), {}, true);
  host_.setProjectBasePath({});
  host_.setMcpOriginalProjectPath({});
  host_.applyProjectMetadata(document_.project().metadata);
  host_.onProjectReplaced();
  host_.pushUndoState(undoLabel);
  host_.updateWindowTitle();
  host_.setStatusMessage(undoLabel);
  return true;
}

bool LiveBridgeTarget::saveProject(const std::filesystem::path& path,
                                   bool allowVizOverwrite,
                                   std::string* outError,
                                   std::filesystem::path* outSavedPath) {
  const std::filesystem::path target = path.empty() ? document_.currentPath() : path;
  if (target.empty()) {
    if (outError) *outError = "No target path provided and current project has not been saved yet.";
    return false;
  }
  if (iota::mcp::isVizExtension(target) && !allowVizOverwrite && iota::core::pathExistsNoThrow(target)) {
    if (outError) {
      *outError =
          "Refusing to overwrite legacy .viz template '" + iota::core::pathToUtf8(target) +
          "' without allow_viz_overwrite=true. Save to a .iota path instead.";
    }
    return false;
  }

  document_.project().metadata.previewWidth = host_.previewWidth();
  document_.project().metadata.previewHeight = host_.previewHeight();
  document_.project().metadata.targetFps = std::clamp(host_.targetFps(), 15, 120);

  std::string err;
  if (!iota::preset_io::saveProjectAutoFormat(document_.project(), target, &err)) {
    if (outError) *outError = err;
    return false;
  }
  document_.setCurrentPath(target);
  host_.setProjectBasePath(target);
  document_.setDirty(false);
  host_.recordProjectInLibrary(target);
  host_.updateWindowTitle();
  host_.setStatusMessage("MCP Saved " + iota::core::pathFilenameUtf8(target));
  if (outSavedPath) {
    *outSavedPath = target;
  }
  return true;
}

void LiveBridgeTarget::commitEdit(const std::string& label,
                                  bool invalidateAssets,
                                  bool resetSim) {
  host_.onBeforeCommitEdit(invalidateAssets, resetSim);
  const std::string effective = label.empty() ? "MCP Edit" : label;
  host_.pushUndoState(effective);
  host_.setStatusMessage(effective);
}

bool LiveBridgeTarget::undo(std::string* outLabel) {
  if (!document_.undoStack().canUndo()) {
    return false;
  }
  const std::string desc = document_.undoStack().undoDescription();
  host_.performUndo();
  if (outLabel) *outLabel = desc;
  return true;
}

bool LiveBridgeTarget::redo(std::string* outLabel) {
  if (!document_.undoStack().canRedo()) {
    return false;
  }
  const std::string desc = document_.undoStack().redoDescription();
  host_.performRedo();
  if (outLabel) *outLabel = desc;
  return true;
}

bool LiveBridgeTarget::renderPreviewPng(int width,
                                        int height,
                                        double timeSec,
                                        int preRollFrames,
                                        bool fxaa,
                                        std::vector<uint8_t>& outPng,
                                        iota::engine::RenderFrameStats& outStats,
                                        std::string* outError,
                                        std::string targetCompositionId) {
  return host_.renderPreviewPng(
      width, height, timeSec, preRollFrames, fxaa, outPng, outStats, outError, std::move(targetCompositionId));
}

bool LiveBridgeTarget::exportVideo(const iota::export_video::ExportSettings& settings,
                                   std::string* outError,
                                   std::string* outEncoderUsed,
                                   bool* outUsedFallback,
                                   std::string* outFallbackNotice) {
  return host_.exportVideo(settings, outError, outEncoderUsed, outUsedFallback, outFallbackNotice);
}

bool LiveBridgeTarget::controlPlayback(std::string_view action,
                                       std::optional<double> seekSec,
                                       std::string* outError) {
  if (seekSec.has_value()) {
    const double clamped = std::max(0.0, *seekSec);
    transport_.seekSeconds(audio_, clamped);
  }
  if (action == "play") {
    audio_.play();
  } else if (action == "pause") {
    audio_.pause();
  } else if (action == "stop") {
    audio_.stop();
    transport_.resetPlayAccum(0.0);
  } else if (action == "toggle") {
    if (audio_.isPlaying()) {
      audio_.pause();
    } else {
      audio_.play();
    }
  } else if (action == "seek") {
    if (!seekSec.has_value()) {
      if (outError) *outError = "Action 'seek' requires seek_sec.";
      return false;
    }
  } else if (!action.empty()) {
    if (outError) *outError = "Unknown playback action: " + std::string(action);
    return false;
  }
  return true;
}

int LiveBridgeTarget::previewWidth() const noexcept {
  return host_.previewWidth();
}

int LiveBridgeTarget::previewHeight() const noexcept {
  return host_.previewHeight();
}

int LiveBridgeTarget::targetFps() const noexcept {
  return std::clamp(host_.targetFps(), 15, 120);
}

void LiveBridgeTarget::setPreviewMetrics(int width, int height, int fps) {
  int clampedW = 0;
  int clampedH = 0;
  int clampedFps = 0;
  if (width > 0) {
    clampedW = std::clamp(width, 64, 4096);
    document_.project().metadata.previewWidth = clampedW;
  }
  if (height > 0) {
    clampedH = std::clamp(height, 64, 4096);
    document_.project().metadata.previewHeight = clampedH;
  }
  if (fps > 0) {
    clampedFps = std::clamp(fps, 15, 120);
    document_.project().metadata.targetFps = clampedFps;
  }
  host_.setPreviewMetrics(clampedW, clampedH, clampedFps);
}

bool prepareMcpWorkingCopy(DocumentStore& document,
                           int previewWidth,
                           int previewHeight,
                           int targetFps,
                           std::filesystem::path& outOriginalPath,
                           std::filesystem::path& outWorkingCopyPath,
                           std::string* outError) {
  outOriginalPath.clear();
  outWorkingCopyPath.clear();
  if (document.currentPath().empty() || iota::mcp::isMcpWorkingCopyPath(document.currentPath())) {
    outWorkingCopyPath = document.currentPath();
    return true;
  }

  const std::filesystem::path origPath = document.currentPath();
  const std::filesystem::path copyPath = iota::mcp::computeMcpWorkingCopyPath(origPath);
  document.project().metadata.previewWidth = previewWidth;
  document.project().metadata.previewHeight = previewHeight;
  document.project().metadata.targetFps = std::clamp(targetFps, 15, 120);

  if (!iota::preset_io::saveProjectAutoFormat(document.project(), copyPath, outError)) {
    return false;
  }
  document.setCurrentPath(copyPath);
  document.setDirty(false);
  outOriginalPath = origPath;
  outWorkingCopyPath = copyPath;
  return true;
}

}  // namespace iota::editor_core
