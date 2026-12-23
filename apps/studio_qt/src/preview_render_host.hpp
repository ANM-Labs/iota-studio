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
#include "iota/engine/scene_renderer.hpp"
#include "iota/model/scene.hpp"
#include "iota/rhi/gl45_device.hpp"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QString>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace iota::studio_qt {

/// Application-owned persistent offscreen OpenGL 4.5 Core render host.
/// Decouples SceneRenderer & Gl45RenderDevice completely from volatile ViewportGLWidget
/// lifecycles (floating, re-docking, hiding, resizing, destroying, or multiple viewports).
class PreviewRenderHost {
 public:
  PreviewRenderHost();
  ~PreviewRenderHost();

  PreviewRenderHost(const PreviewRenderHost&) = delete;
  PreviewRenderHost& operator=(const PreviewRenderHost&) = delete;

  bool initialize(std::string* outError = nullptr);
  void shutdown();

  [[nodiscard]] bool isInitialized() const noexcept { return initialized_; }

  bool renderFrame(const iota::model::Project& project,
                   const iota::audio::AudioEngine& audio,
                   const iota::engine::FrameTiming& timing,
                   int width,
                   int height,
                   iota::engine::RenderFrameStats* outStats = nullptr);

  bool readLastFrameRgba(int& outW, int& outH, std::vector<uint8_t>& outRgba, bool flipVertical = true);

  /// Deterministic offscreen preview render (used by MCP live bridge even when all viewports are closed).
  bool renderPreviewRgba(const iota::model::Project& project,
                         const iota::audio::AudioEngine& audio,
                         int width,
                         int height,
                         double timeSec,
                         int preRollFrames,
                         bool fxaa,
                         float visOffsetMs,
                         int targetFps,
                         int& outW,
                         int& outH,
                         std::vector<uint8_t>& outRgba,
                         iota::engine::RenderFrameStats& outStats,
                         std::string* outError = nullptr,
                         std::string targetCompositionId = {});

  void invalidateLocalAssets();
  void resetSimulation();
  void setProjectBasePath(const std::filesystem::path& path);

  [[nodiscard]] bool hasOutput() const noexcept { return outputTextureId_ != 0 && outputWidth_ > 0 && outputHeight_ > 0; }
  [[nodiscard]] uint32_t outputTextureId() const noexcept { return outputTextureId_; }
  [[nodiscard]] int outputWidth() const noexcept { return outputWidth_; }
  [[nodiscard]] int outputHeight() const noexcept { return outputHeight_; }
  [[nodiscard]] void* outputFence() const noexcept { return outputFence_; }
  [[nodiscard]] uint64_t frameCount() const noexcept { return frameCount_; }

  [[nodiscard]] const iota::engine::RenderFrameStats& lastStats() const noexcept { return lastStats_; }
  [[nodiscard]] QString gpuDeviceName() const;
  [[nodiscard]] QString glVersionString() const;

 private:
  struct ScopedCurrent {
    QOpenGLContext* ctx = nullptr;
    bool active = false;
    ScopedCurrent(QOpenGLContext& c, QOffscreenSurface& s) noexcept : ctx(&c) {
      active = ctx->makeCurrent(&s);
    }
    ~ScopedCurrent() {
      if (active && ctx) {
        ctx->doneCurrent();
      }
    }
    ScopedCurrent(const ScopedCurrent&) = delete;
    ScopedCurrent& operator=(const ScopedCurrent&) = delete;
  };

  void releaseFenceLocked();

  QOffscreenSurface surface_;
  QOpenGLContext context_;
  std::unique_ptr<iota::rhi::Gl45RenderDevice> device_;
  iota::engine::SceneRenderer renderer_;
  iota::engine::RenderFrameStats lastStats_;

  QString gpuName_;
  QString glVersion_;

  uint32_t outputTextureId_ = 0;
  int outputWidth_ = 0;
  int outputHeight_ = 0;
  void* outputFence_ = nullptr;
  uint64_t frameCount_ = 0;
  bool initialized_ = false;
};

}  // namespace iota::studio_qt
