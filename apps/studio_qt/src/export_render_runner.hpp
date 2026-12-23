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
#include "iota/export/video_exporter.hpp"
#include "iota/model/scene.hpp"

#include <QObject>
#include <QString>

#include <atomic>
#include <filesystem>
#include <memory>
#include <optional>

class QOffscreenSurface;
class QThread;

namespace iota::studio_qt {

/// Runs VideoExportSession on a dedicated worker thread with its own UNSHARED
/// OpenGL 4.5 Core context, Gl45RenderDevice, SceneRenderer, and immutable CoW Project snapshot.
/// Completely independent of ViewportGLWidget and PreviewRenderHost lifecycles.
class ExportRenderRunner : public QObject {
  Q_OBJECT

 public:
  explicit ExportRenderRunner(QObject* parent = nullptr);
  ~ExportRenderRunner() override;

  ExportRenderRunner(const ExportRenderRunner&) = delete;
  ExportRenderRunner& operator=(const ExportRenderRunner&) = delete;

  bool startExport(iota::model::Project projectSnapshot,
                   const iota::audio::AudioEngine& audio,
                   const iota::export_video::ExportSettings& settings,
                   std::filesystem::path projectBasePath,
                   std::optional<iota::export_video::HardwareEncoderCapabilities> cachedCaps = std::nullopt,
                   QString* outError = nullptr);

  void cancel();
  void waitForFinished();

  [[nodiscard]] bool isRunning() const noexcept { return running_.load(); }

 Q_SIGNALS:
  void progressChanged(int encodedFrames, int totalFrames, const QString& encoderName);
  void finished(bool ok, const QString& message, const QString& outputPath);

 private:
  void cleanupWorker();

  std::unique_ptr<QOffscreenSurface> surface_;
  QThread* worker_ = nullptr;
  std::atomic<bool> cancelRequested_{false};
  std::atomic<bool> running_{false};
};

}  // namespace iota::studio_qt
