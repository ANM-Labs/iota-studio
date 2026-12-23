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

#include "export_render_runner.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/engine/scene_renderer.hpp"
#include "iota/rhi/gl45_device.hpp"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QThread>

#include <string>

namespace iota::studio_qt {

namespace {

void* exportGlProcResolver(const char* name, void* userData) {
  auto* ctx = static_cast<QOpenGLContext*>(userData);
  if (!ctx || !name) return nullptr;
  return reinterpret_cast<void*>(ctx->getProcAddress(name));
}

}  // namespace

ExportRenderRunner::ExportRenderRunner(QObject* parent) : QObject(parent) {}

ExportRenderRunner::~ExportRenderRunner() {
  cancel();
  waitForFinished();
  cleanupWorker();
}

void ExportRenderRunner::cancel() {
  cancelRequested_.store(true);
}

void ExportRenderRunner::waitForFinished() {
  if (worker_) {
    worker_->wait();
  }
}

void ExportRenderRunner::cleanupWorker() {
  if (worker_) {
    if (worker_->isRunning()) {
      cancelRequested_.store(true);
      worker_->wait();
    }
    delete worker_;
    worker_ = nullptr;
  }
  if (surface_) {
    if (surface_->isValid()) {
      surface_->destroy();
    }
    surface_.reset();
  }
}

bool ExportRenderRunner::startExport(
    iota::model::Project projectSnapshot,
    const iota::audio::AudioEngine& audio,
    const iota::export_video::ExportSettings& settings,
    std::filesystem::path projectBasePath,
    std::optional<iota::export_video::HardwareEncoderCapabilities> cachedCaps,
    QString* outError) {
  if (running_.load()) {
    if (outError) *outError = QStringLiteral("An export is already running.");
    return false;
  }
  cleanupWorker();

  // Wayland/EGL requirement: QOffscreenSurface MUST be created on the GUI thread
  // before the worker thread calls QOpenGLContext::makeCurrent(surface).
  QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
  fmt.setRenderableType(QSurfaceFormat::OpenGL);
  fmt.setVersion(4, 5);
  fmt.setProfile(QSurfaceFormat::CoreProfile);
  fmt.setDepthBufferSize(0);
  fmt.setStencilBufferSize(0);

  surface_ = std::make_unique<QOffscreenSurface>();
  surface_->setFormat(fmt);
  surface_->create();
  if (!surface_->isValid()) {
    surface_.reset();
    if (outError) *outError = QStringLiteral("Failed to create offscreen surface for export.");
    return false;
  }

  cancelRequested_.store(false);
  running_.store(true);

  QOffscreenSurface* rawSurface = surface_.get();
  const iota::audio::AudioEngine* audioPtr = &audio;
  const QString outPathQt = QString::fromStdString(iota::core::pathToUtf8(settings.outputPath));

  worker_ = QThread::create([this,
                             rawSurface,
                             fmt,
                             snapshot = std::move(projectSnapshot),
                             audioPtr,
                             settings,
                             projectBasePath = std::move(projectBasePath),
                             cachedCaps,
                             outPathQt]() mutable {
    bool ok = false;
    QString message;

    // Dedicated UNSHARED OpenGL 4.5 Core context — zero contention with PreviewRenderHost.
    QOpenGLContext ctx;
    ctx.setFormat(fmt);
    if (!ctx.create() || !ctx.makeCurrent(rawSurface)) {
      message = QStringLiteral("Failed to create/activate worker OpenGL 4.5 Core context.");
    } else {
      iota::rhi::Gl45RenderDevice device;
      iota::engine::SceneRenderer renderer;
      std::string err;

      if (!device.initialize(&exportGlProcResolver, &ctx, &err)) {
        message = QStringLiteral("Export GL init failed: %1").arg(QString::fromStdString(err));
      } else if (!renderer.initialize(&device, &err)) {
        message = QStringLiteral("Export renderer init failed: %1").arg(QString::fromStdString(err));
        device.shutdown();
      } else {
        renderer.setProjectBasePath(projectBasePath);
        iota::export_video::VideoExportSession session;
        const auto* capsPtr = cachedCaps.has_value() ? &(*cachedCaps) : nullptr;
        if (!session.begin(settings, *audioPtr, &err, capsPtr)) {
          message = QStringLiteral("Export begin failed: %1").arg(QString::fromStdString(err));
        } else {
          const QString encName = QString::fromStdString(session.activeEncoderDisplayName());
          const int total = session.totalFrames();
          int lastReported = -1;
          bool aborted = false;

          while (!session.isDone()) {
            if (cancelRequested_.load()) {
              aborted = true;
              session.cancel();
              message = QStringLiteral("Export cancelled.");
              break;
            }
            if (!session.stepFrame(device, renderer, snapshot, *audioPtr, &err)) {
              aborted = true;
              session.cancel();
              message = QStringLiteral("Export frame failed: %1").arg(QString::fromStdString(err));
              break;
            }
            const int enc = session.encodedFrames();
            if (enc != lastReported && (enc == total || enc % 2 == 0)) {
              lastReported = enc;
              Q_EMIT progressChanged(enc, total, encName);
            }
          }

          if (!aborted) {
            if (session.finish(&err)) {
              ok = true;
              message = QStringLiteral("Exported %1 frame(s) via %2")
                            .arg(session.encodedFrames())
                            .arg(encName);
              if (session.usedCpuFallback() && !session.fallbackNotice().empty()) {
                message += QStringLiteral(" (CPU fallback: %1)")
                               .arg(QString::fromStdString(session.fallbackNotice()));
              }
            } else {
              message = QStringLiteral("Export finish failed: %1").arg(QString::fromStdString(err));
            }
          }
        }

        renderer.shutdown();
        device.shutdown();
      }
      ctx.doneCurrent();
    }

    running_.store(false);
    Q_EMIT finished(ok, message, outPathQt);
  });

  connect(worker_, &QThread::finished, this, [this]() {
    cleanupWorker();
  }, Qt::QueuedConnection);

  worker_->start();
  return true;
}

}  // namespace iota::studio_qt
