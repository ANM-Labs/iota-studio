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

#include "preview_render_host.hpp"

#include <QOpenGLFunctions>
#include <QSurfaceFormat>

#include <algorithm>

namespace iota::studio_qt {

namespace {

void* qtGlProcResolver(const char* name, void* userData) {
  auto* ctx = static_cast<QOpenGLContext*>(userData);
  if (!ctx || !name) {
    return nullptr;
  }
  return reinterpret_cast<void*>(ctx->getProcAddress(name));
}

}  // namespace

PreviewRenderHost::PreviewRenderHost() = default;

PreviewRenderHost::~PreviewRenderHost() {
  shutdown();
}

bool PreviewRenderHost::initialize(std::string* outError) {
  if (initialized_) {
    return true;
  }

  QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
  fmt.setRenderableType(QSurfaceFormat::OpenGL);
  fmt.setVersion(4, 5);
  fmt.setProfile(QSurfaceFormat::CoreProfile);
  fmt.setDepthBufferSize(0);
  fmt.setStencilBufferSize(0);

  surface_.setFormat(fmt);
  surface_.create();
  if (!surface_.isValid()) {
    if (outError) *outError = "Failed to create QOffscreenSurface for PreviewRenderHost.";
    return false;
  }

  context_.setFormat(fmt);
  if (auto* share = QOpenGLContext::globalShareContext()) {
    context_.setShareContext(share);
  }
  if (!context_.create()) {
    if (outError) *outError = "Failed to create OpenGL 4.5 Core QOpenGLContext for PreviewRenderHost.";
    surface_.destroy();
    return false;
  }

  {
    ScopedCurrent guard(context_, surface_);
    if (!guard.active) {
      if (outError) *outError = "Failed to make PreviewRenderHost OpenGL context current.";
      return false;
    }

    device_ = std::make_unique<iota::rhi::Gl45RenderDevice>();
    if (!device_->initialize(&qtGlProcResolver, &context_, outError)) {
      device_.reset();
      return false;
    }

    if (!renderer_.initialize(device_.get(), outError)) {
      device_->shutdown();
      device_.reset();
      return false;
    }

    const auto info = device_->gpuDeviceInfo();
    gpuName_ = QString::fromStdString(info.rendererName);
    glVersion_ = QString::fromStdString(info.apiVersion);
  }

  initialized_ = true;
  return true;
}

void PreviewRenderHost::releaseFenceLocked() {
  if (device_ && outputFence_) {
    device_->destroySyncFence(outputFence_);
    outputFence_ = nullptr;
  }
}

void PreviewRenderHost::shutdown() {
  if (!initialized_ && !device_) {
    return;
  }

  if (context_.isValid() && surface_.isValid()) {
    ScopedCurrent guard(context_, surface_);
    if (guard.active) {
      releaseFenceLocked();
      renderer_.shutdown();
      if (device_) {
        device_->shutdown();
      }
    }
  }
  device_.reset();
  outputTextureId_ = 0;
  outputWidth_ = 0;
  outputHeight_ = 0;
  outputFence_ = nullptr;
  initialized_ = false;
  if (surface_.isValid()) {
    surface_.destroy();
  }
}

bool PreviewRenderHost::renderFrame(const iota::model::Project& project,
                                    const iota::audio::AudioEngine& audio,
                                    const iota::engine::FrameTiming& timing,
                                    int width,
                                    int height,
                                    iota::engine::RenderFrameStats* outStats) {
  if (!initialized_ || !device_) {
    return false;
  }
  const int w = std::clamp(width, 64, 4096);
  const int h = std::clamp(height, 64, 4096);

  ScopedCurrent guard(context_, surface_);
  if (!guard.active) {
    return false;
  }

  releaseFenceLocked();

  iota::engine::RenderFrameStats stats;
  const auto rt = renderer_.renderFrame(project, audio, timing, w, h, {}, &stats);
  lastStats_ = stats;
  if (outStats) {
    *outStats = stats;
  }
  if (!rt) {
    outputTextureId_ = 0;
    return false;
  }

  const auto tex = renderer_.finalOutputTexture();
  outputTextureId_ = static_cast<uint32_t>(device_->nativeTextureId(tex));
  outputWidth_ = w;
  outputHeight_ = h;
  outputFence_ = device_->createSyncFence();
  ++frameCount_;
  return outputTextureId_ != 0;
}

bool PreviewRenderHost::readLastFrameRgba(int& outW,
                                          int& outH,
                                          std::vector<uint8_t>& outRgba,
                                          bool flipVertical) {
  if (!initialized_ || !device_) {
    return false;
  }
  ScopedCurrent guard(context_, surface_);
  if (!guard.active) {
    return false;
  }
  const auto rt = renderer_.finalRenderTarget();
  if (!rt) {
    return false;
  }
  return device_->readRenderTargetRgba(rt, outW, outH, outRgba, flipVertical);
}

bool PreviewRenderHost::renderPreviewRgba(const iota::model::Project& project,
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
                                          std::string* outError,
                                          std::string targetCompositionId) {
  if (!initialized_ || !device_) {
    if (outError) *outError = "PreviewRenderHost is not initialized.";
    return false;
  }
  const int w = std::clamp(width > 0 ? width : 1280, 64, 4096);
  const int h = std::clamp(height > 0 ? height : 720, 64, 4096);
  const int roll = std::clamp(preRollFrames, 0, 120);
  const int safeFps = std::clamp(targetFps, 15, 120);
  const float dt = 1.0f / static_cast<float>(safeFps);
  const double tTarget = std::max(0.0, timeSec);

  ScopedCurrent guard(context_, surface_);
  if (!guard.active) {
    if (outError) *outError = "Failed to make PreviewRenderHost OpenGL context current.";
    return false;
  }

  releaseFenceLocked();
  renderer_.resetSimulation();
  iota::rhi::RenderTargetHandle finalRt{};
  for (int i = -roll; i <= 0; ++i) {
    const double tFrame = std::max(0.0, tTarget + static_cast<double>(i) * dt);
    iota::engine::FrameTiming timing;
    timing.dt = dt;
    timing.totalTimeSec = tFrame;
    timing.playAccumTimeSec = tFrame;
    timing.isExporting = true;
    timing.visOffsetMs = visOffsetMs;
    timing.fxaaEnabled = fxaa;
    timing.fpsStat = static_cast<float>(safeFps);
    timing.targetCompositionId = targetCompositionId;

    finalRt = renderer_.renderFrame(project, audio, timing, w, h, {}, &outStats);
    if (!finalRt) {
      if (outError) *outError = "SceneRenderer returned null render target.";
      return false;
    }
  }

  if (!device_->readRenderTargetRgba(finalRt, outW, outH, outRgba, true) || outW != w || outH != h) {
    if (outError) *outError = "Failed to read rendered preview framebuffer.";
    return false;
  }
  return true;
}

void PreviewRenderHost::invalidateLocalAssets() {
  if (!initialized_) return;
  ScopedCurrent guard(context_, surface_);
  if (guard.active) {
    renderer_.invalidateLocalAssets();
  }
}

void PreviewRenderHost::resetSimulation() {
  if (!initialized_) return;
  ScopedCurrent guard(context_, surface_);
  if (guard.active) {
    renderer_.resetSimulation();
  }
}

void PreviewRenderHost::setProjectBasePath(const std::filesystem::path& path) {
  renderer_.setProjectBasePath(path);
}

QString PreviewRenderHost::gpuDeviceName() const {
  return gpuName_;
}

QString PreviewRenderHost::glVersionString() const {
  return glVersion_;
}

}  // namespace iota::studio_qt
