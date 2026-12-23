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
