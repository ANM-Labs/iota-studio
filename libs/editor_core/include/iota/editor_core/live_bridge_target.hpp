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

#include "iota/audio/audio_engine.hpp"
#include "iota/editor_core/document_store.hpp"
#include "iota/editor_core/transport_controller.hpp"
#include "iota/mcp/studio_session.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace iota::editor_core {

/// Frontend-provided callbacks connecting the UI-independent `LiveBridgeTarget`
/// to a concrete desktop host (ImGui `EditorApp`, future Qt 6 shell, or test mocks).
class ILiveBridgeHost {
 public:
  virtual ~ILiveBridgeHost() = default;

  [[nodiscard]] virtual int previewWidth() const noexcept = 0;
  [[nodiscard]] virtual int previewHeight() const noexcept = 0;
  [[nodiscard]] virtual int targetFps() const noexcept = 0;
  [[nodiscard]] virtual double visOffsetMs() const noexcept = 0;

  /// Called with clamped positive values for each dimension/rate to update (`<= 0` means unchanged).
  virtual void setPreviewMetrics(int width, int height, int fps) = 0;

  virtual void setProjectBasePath(const std::filesystem::path& path) = 0;
  virtual void setMcpOriginalProjectPath(const std::filesystem::path& path) = 0;
  virtual void applyProjectMetadata(const iota::model::ProjectMetadata& meta) = 0;

  /// Called after `DocumentStore::resetProject` so the host can update selection and invalidate caches/sim.
  virtual void onProjectReplaced() = 0;

  /// Called right before `pushUndoState` in `commitEdit` so the host can clamp selection / invalidate caches / reset sim.
  virtual void onBeforeCommitEdit(bool invalidateAssets, bool resetSim) = 0;

  virtual void pushUndoState(const std::string& label) = 0;
  virtual void performUndo() = 0;
  virtual void performRedo() = 0;

  virtual void recordProjectInLibrary(const std::filesystem::path& path) = 0;
  virtual void updateWindowTitle() = 0;
  virtual void setStatusMessage(const std::string& message) = 0;

  virtual bool renderPreviewPng(int width,
                                int height,
                                double timeSec,
                                int preRollFrames,
                                bool fxaa,
                                std::vector<uint8_t>& outPng,
                                iota::engine::RenderFrameStats& outStats,
                                std::string* outError,
                                std::string targetCompositionId) = 0;

  virtual bool exportVideo(const iota::export_video::ExportSettings& settings,
                           std::string* outError,
                           std::string* outEncoderUsed,
                           bool* outUsedFallback,
                           std::string* outFallbackNotice) = 0;
};

/// Shared `IStudioBridgeTarget` implementation for live desktop frontends backed by
/// `DocumentStore`, `TransportController`, `AudioEngine`, and an `ILiveBridgeHost`.
class LiveBridgeTarget final : public iota::mcp::IStudioBridgeTarget {
 public:
  LiveBridgeTarget(DocumentStore& document,
                   TransportController& transport,
                   iota::audio::AudioEngine& audio,
                   ILiveBridgeHost& host) noexcept;

  [[nodiscard]] bool isLiveStudio() const noexcept override { return true; }
  [[nodiscard]] iota::model::Project& project() noexcept override { return document_.project(); }
  [[nodiscard]] const iota::model::Project& project() const noexcept override { return document_.project(); }
  [[nodiscard]] iota::audio::AudioEngine& audio() noexcept override { return audio_; }
  [[nodiscard]] const iota::audio::AudioEngine& audio() const noexcept override { return audio_; }
  [[nodiscard]] std::filesystem::path currentProjectPath() const override { return document_.currentPath(); }

  bool loadProject(const std::filesystem::path& path,
                   std::string* outError,
                   std::filesystem::path* outWorkingCopyPath = nullptr) override;

  bool createNewProject(iota::model::Project project,
                        const std::string& undoLabel) override;

  bool saveProject(const std::filesystem::path& path,
                   bool allowVizOverwrite,
                   std::string* outError,
                   std::filesystem::path* outSavedPath = nullptr) override;

  void commitEdit(const std::string& label,
                  bool invalidateAssets = false,
                  bool resetSim = false) override;

  [[nodiscard]] bool canUndo() const noexcept override { return document_.undoStack().canUndo(); }
  [[nodiscard]] bool canRedo() const noexcept override { return document_.undoStack().canRedo(); }
  bool undo(std::string* outLabel = nullptr) override;
  bool redo(std::string* outLabel = nullptr) override;

  bool renderPreviewPng(int width,
                        int height,
                        double timeSec,
                        int preRollFrames,
                        bool fxaa,
                        std::vector<uint8_t>& outPng,
                        iota::engine::RenderFrameStats& outStats,
                        std::string* outError,
                        std::string targetCompositionId = {}) override;

  bool exportVideo(const iota::export_video::ExportSettings& settings,
                   std::string* outError,
                   std::string* outEncoderUsed = nullptr,
                   bool* outUsedFallback = nullptr,
                   std::string* outFallbackNotice = nullptr) override;

  bool controlPlayback(std::string_view action,
                       std::optional<double> seekSec,
                       std::string* outError) override;

  [[nodiscard]] int previewWidth() const noexcept override;
  [[nodiscard]] int previewHeight() const noexcept override;
  [[nodiscard]] int targetFps() const noexcept override;
  void setPreviewMetrics(int width, int height, int fps) override;

 private:
  DocumentStore& document_;
  TransportController& transport_;
  iota::audio::AudioEngine& audio_;
  ILiveBridgeHost& host_;
};

/// If `document.currentPath()` is non-empty and not already an MCP working copy, saves a sibling
/// `.mcp.iota` copy, updates `document` path/dirty state, and returns the original and working-copy paths.
/// Returns `false` only if saving the working copy fails.
bool prepareMcpWorkingCopy(DocumentStore& document,
                           int previewWidth,
                           int previewHeight,
                           int targetFps,
                           std::filesystem::path& outOriginalPath,
                           std::filesystem::path& outWorkingCopyPath,
                           std::string* outError = nullptr);

}  // namespace iota::editor_core
