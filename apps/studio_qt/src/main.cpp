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
#include "studio_main_window.hpp"
#include "svg_icon_engine.hpp"
#include "theme_manager.hpp"
#include "viewport_gl_widget.hpp"

#include "iota/audio/audio_decoder.hpp"
#include "iota/audio/audio_engine.hpp"
#include "iota/core/utf8_path.hpp"
#include "iota/model/scene.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QSurfaceFormat>

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool hasNonBlackPixels(const std::vector<uint8_t>& rgba) {
  for (size_t i = 0; i + 3 < rgba.size(); i += 4) {
    if (rgba[i] > 2 || rgba[i + 1] > 2 || rgba[i + 2] > 2) {
      return true;
    }
  }
  return false;
}

int runSmokeTest(iota::studio_qt::ThemeManager& theme) {
  theme.setColorSchemeMode(iota::studio_qt::ColorSchemeMode::IotaDark, false);
  theme.setColorSchemeMode(iota::studio_qt::ColorSchemeMode::IotaLight, false);
  theme.setWidgetStyleMode(iota::studio_qt::WidgetStyleMode::Fusion, false);
  theme.setColorSchemeMode(iota::studio_qt::ColorSchemeMode::FollowSystem, false);
  auto icon = iota::studio_qt::makeTintedIcon(theme, iota::studio_qt::IconId::Play);
  if (icon.pixmap(24, 24).isNull()) {
    std::cerr << "Smoke test failed: tinted SVG icon returned null pixmap\n";
    return 1;
  }

  iota::studio_qt::PreviewRenderHost host;
  std::string err;
  if (!host.initialize(&err)) {
    std::cerr << "Smoke test failed: PreviewRenderHost::initialize: " << err << "\n";
    return 1;
  }

  auto project = iota::model::createStarterProject();
  iota::audio::AudioEngine audio;
  if (!audio.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 4.0, 44100, 0.35f, "Smoke"))) {
    std::cerr << "Smoke test failed: could not load synthetic test tone\n";
    return 1;
  }

  for (int i = 0; i < 5; ++i) {
    iota::engine::FrameTiming timing;
    timing.dt = 1.0f / 60.0f;
    timing.totalTimeSec = i * timing.dt;
    timing.playAccumTimeSec = timing.totalTimeSec;
    if (!host.renderFrame(project, audio, timing, 640, 360)) {
      std::cerr << "Smoke test failed: renderFrame failed at frame " << i << "\n";
      host.shutdown();
      return 1;
    }
  }

  int rw = 0;
  int rh = 0;
  std::vector<uint8_t> rgba;
  if (!host.readLastFrameRgba(rw, rh, rgba) || rw != 640 || rh != 360 || !hasNonBlackPixels(rgba)) {
    std::cerr << "Smoke test failed: readLastFrameRgba invalid or all black (" << rw << "x" << rh << ")\n";
    host.shutdown();
    return 1;
  }

  const QString gpu = host.gpuDeviceName();
  host.shutdown();
  std::cout << "iota_studio_qt smoke test passed (gpu=\"" << gpu.toStdString()
            << "\", nativeStyle=" << theme.nativeStyleName().toStdString() << ")\n";
  return 0;
}

int runGlValidationTest(iota::studio_qt::ThemeManager& theme) {
  iota::studio_qt::PreviewRenderHost host;
  std::string err;
  if (!host.initialize(&err)) {
    std::cerr << "GL validation failed: initialize: " << err << "\n";
    return 1;
  }

  auto project = iota::model::createStarterProject();
  iota::audio::AudioEngine audio;
  audio.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 4.0, 44100, 0.35f, "GLVal"));

  iota::engine::FrameTiming timing;
  timing.dt = 1.0f / 60.0f;

  // 1. Render with zero viewports (hidden-viewport offscreen render)
  timing.totalTimeSec = 0.05;
  timing.playAccumTimeSec = 0.05;
  if (!host.renderFrame(project, audio, timing, 640, 360)) {
    std::cerr << "GL validation failed: hidden-viewport renderFrame failed\n";
    return 1;
  }
  int rw = 0;
  int rh = 0;
  std::vector<uint8_t> rgba;
  if (!host.readLastFrameRgba(rw, rh, rgba) || !hasNonBlackPixels(rgba)) {
    std::cerr << "GL validation failed: hidden-viewport readback black/failed\n";
    return 1;
  }

  // 2. Two simultaneous ViewportGLWidget presenters sharing one PreviewRenderHost
  {
    iota::studio_qt::ViewportGLWidget vp1;
    iota::studio_qt::ViewportGLWidget vp2;
    vp1.setHost(&host);
    vp2.setHost(&host);
    vp1.setSurfaceTokens(theme.tokens());
    vp2.setSurfaceTokens(theme.tokens());
    vp1.resize(320, 180);
    vp2.resize(320, 180);
    vp1.show();
    vp2.show();
    QCoreApplication::processEvents();
    timing.totalTimeSec += timing.dt;
    timing.playAccumTimeSec = timing.totalTimeSec;
    if (!host.renderFrame(project, audio, timing, 640, 360)) {
      std::cerr << "GL validation failed: dual-viewport renderFrame failed\n";
      return 1;
    }
    vp1.repaint();
    vp2.repaint();
    QCoreApplication::processEvents();
  }

  // 3. Create/show/hide/resize/destroy ViewportGLWidget 20x while PreviewRenderHost stays alive
  const uint32_t firstTex = host.outputTextureId();
  for (int i = 0; i < 20; ++i) {
    iota::studio_qt::ViewportGLWidget vp;
    vp.setHost(&host);
    vp.setSurfaceTokens(theme.tokens());
    vp.resize(240 + (i % 4) * 40, 135 + (i % 4) * 20);
    vp.show();
    QCoreApplication::processEvents();
    timing.totalTimeSec += timing.dt;
    timing.playAccumTimeSec = timing.totalTimeSec;
    if (!host.renderFrame(project, audio, timing, 640, 360)) {
      std::cerr << "GL validation failed: renderFrame failed during cycle " << i << "\n";
      return 1;
    }
    vp.repaint();
    vp.hide();
    QCoreApplication::processEvents();
  }
  if (host.outputTextureId() != firstTex && host.outputTextureId() == 0) {
    std::cerr << "GL validation failed: outputTextureId lost after viewport churn\n";
    return 1;
  }

  host.shutdown();
  std::cout << "iota_studio_qt GL validation passed (hidden + dual viewport + 20x churn, frames="
            << host.frameCount() << ")\n";
  return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
  QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
  QSurfaceFormat fmt;
  fmt.setRenderableType(QSurfaceFormat::OpenGL);
  fmt.setVersion(4, 5);
  fmt.setProfile(QSurfaceFormat::CoreProfile);
  fmt.setSwapInterval(1);
  QSurfaceFormat::setDefaultFormat(fmt);

  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName(QStringLiteral("ANM Labs"));
  QCoreApplication::setApplicationName(QStringLiteral("Iota Studio"));
  QCoreApplication::setApplicationVersion(QStringLiteral("2.8.0"));

  QCommandLineParser parser;
  parser.setApplicationDescription(QStringLiteral("Iota Studio (Qt 6 Shell)"));
  parser.addHelpOption();
  QCommandLineOption smokeOpt(QStringLiteral("smoke-test"), QStringLiteral("Run headless smoke test."));
  QCommandLineOption glValOpt(QStringLiteral("gl-validation-test"), QStringLiteral("Run OpenGL viewport lifecycle validation."));
  parser.addOption(smokeOpt);
  parser.addOption(glValOpt);
  parser.addPositionalArgument(QStringLiteral("project"), QStringLiteral("Optional .iota/.viz/.json project to open."));
  parser.process(app);

  iota::studio_qt::ThemeManager theme;
  theme.loadSettings();
  theme.apply();

  if (parser.isSet(smokeOpt)) {
    return runSmokeTest(theme);
  }
  if (parser.isSet(glValOpt)) {
    return runGlValidationTest(theme);
  }

  iota::studio_qt::StudioMainWindow win(theme);
  const QStringList args = parser.positionalArguments();
  if (!args.isEmpty()) {
    win.openProjectFile(iota::core::pathFromUtf8(args.first().toStdString()));
  }
  win.show();
  return app.exec();
}
