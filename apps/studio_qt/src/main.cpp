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

#include "code_editor_widget.hpp"
#include "command_palette_dialog.hpp"
#include "docs_widget.hpp"
#include "graph_editor_widget.hpp"
#include "hierarchy_model.hpp"
#include "preview_render_host.hpp"
#include "property_inspector_widget.hpp"
#include "scrub_spin_box.hpp"
#include "script_editor_widget.hpp"
#include "shader_editor_widget.hpp"
#include "sound_keys_widget.hpp"
#include "studio_main_window.hpp"
#include "svg_icon_engine.hpp"
#include "theme_manager.hpp"
#include "timeline_widget.hpp"
#include "viewport_gl_widget.hpp"
#include "workspace_dock_manager.hpp"
#ifdef IOTA_ENABLE_VIDEO_EXPORT
#include "export_render_runner.hpp"
#endif

#include "iota/audio/audio_decoder.hpp"
#include "iota/audio/audio_engine.hpp"
#include "iota/core/utf8_path.hpp"
#include "iota/editor_core/clipboard_service.hpp"
#include "iota/editor_core/command_registry.hpp"
#include "iota/editor_core/document_store.hpp"
#include "iota/editor_core/edit_commands.hpp"
#include "iota/editor_core/property_schema.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/model/scene.hpp"
#ifdef IOTA_ENABLE_MCP
#include "iota/mcp/png_encode.hpp"
#endif

#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPointer>
#include <QSurfaceFormat>

#include <chrono>
#include <cstdint>
#include <filesystem>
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

int runPhase2ValidationTest(iota::studio_qt::ThemeManager& theme) {
  // 1. HierarchyModel + EditCommands + PropertySchema check
  iota::editor_core::DocumentStore doc(16);
  doc.resetProject(iota::model::createStarterProject(), {}, false);
  iota::editor_core::ElementSelection sel;
  iota::studio_qt::HierarchyModel hModel(&doc.project());
  if (hModel.rowCount() <= 0) {
    std::cerr << "Phase 2 validation failed: empty HierarchyModel\n";
    return 1;
  }
  const int origElems = hModel.rowCount(hModel.indexForComposition(0));
  sel.selectSingleElement(0, 0);
  auto dupRes = iota::editor_core::edits::duplicateSelection(doc.project(), sel);
  if (!dupRes.mutated) {
    std::cerr << "Phase 2 validation failed: duplicateSelection did not mutate\n";
    return 1;
  }
  doc.commitSnapshot(dupRes.undoLabel);
  hModel.reloadModel();
  if (hModel.rowCount(hModel.indexForComposition(0)) != origElems + 1) {
    std::cerr << "Phase 2 validation failed: HierarchyModel rowCount mismatch after duplicate\n";
    return 1;
  }
  doc.undo();
  hModel.reloadModel();
  if (hModel.rowCount(hModel.indexForComposition(0)) != origElems) {
    std::cerr << "Phase 2 validation failed: undo failed to restore element count\n";
    return 1;
  }
  iota::studio_qt::PropertyInspectorWidget insp(&doc.project(), &sel);
  insp.setSurfaceTokens(theme.tokens());
  insp.rebuild();

  // 2. Hidden-viewport MCP preview PNG check
  iota::audio::AudioEngine audio;
  if (!audio.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 2.0, 44100, 0.35f, "P2Val"))) {
    std::cerr << "Phase 2 validation failed: could not load synthetic audio\n";
    return 1;
  }
  iota::studio_qt::PreviewRenderHost previewHost;
  std::string err;
  if (!previewHost.initialize(&err)) {
    std::cerr << "Phase 2 validation failed: PreviewRenderHost init: " << err << "\n";
    return 1;
  }
#ifdef IOTA_ENABLE_MCP
  {
    int rw = 0;
    int rh = 0;
    std::vector<uint8_t> rgba;
    iota::engine::RenderFrameStats st;
    if (!previewHost.renderPreviewRgba(doc.project(), audio, 320, 180, 0.1, 1, false, 0.0f, 30,
                                       rw, rh, rgba, st, &err)) {
      std::cerr << "Phase 2 validation failed: hidden-viewport renderPreviewRgba: " << err << "\n";
      return 1;
    }
    const auto png = iota::mcp::encodeRgbaToPng(rw, rh, rgba);
    if (png.size() < 8 || png[0] != 0x89 || png[1] != 'P' || png[2] != 'N' || png[3] != 'G') {
      std::cerr << "Phase 2 validation failed: invalid PNG output\n";
      return 1;
    }
  }
#endif

  // 3. Concurrent Export Independence (worker thread unshared GL context + viewport churn + live edits)
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto tmpOut = std::filesystem::temp_directory_path() /
                        ("iota_qt_p2_export_" + std::to_string(stamp) + ".mp4");
    iota::export_video::ExportSettings settings;
    settings.outputPath = tmpOut;
    settings.width = 640;
    settings.height = 360;
    settings.fps = 30;
    settings.videoBitrateKbps = 2500;
    settings.codec = iota::export_video::VideoCodec::H264;
    settings.encoderBackend = iota::export_video::VideoEncoderBackend::CpuSoftware;
    settings.encoderPreset = iota::export_video::EncoderPreset::Fast;
    settings.startSec = 0.0;
    settings.endSec = 0.5;
    settings.preRollFrames = 2;
    settings.fxaa = false;

    iota::studio_qt::ExportRenderRunner runner;
    QEventLoop loop;
    bool exportOk = false;
    QString exportMsg;
    QObject::connect(&runner, &iota::studio_qt::ExportRenderRunner::finished, &loop,
                     [&](bool ok, const QString& msg, const QString&) {
                       exportOk = ok;
                       exportMsg = msg;
                       loop.quit();
                     });

    QString startErr;
    if (!runner.startExport(doc.project(), audio, settings, {}, std::nullopt, &startErr)) {
      std::cerr << "Phase 2 validation failed: startExport: " << startErr.toStdString() << "\n";
      return 1;
    }

    // Simultaneously churn viewports & mutate the live project on the GUI thread!
    for (int i = 0; i < 6 && runner.isRunning(); ++i) {
      iota::studio_qt::ViewportGLWidget vp;
      vp.setHost(&previewHost);
      vp.setSurfaceTokens(theme.tokens());
      vp.resize(320 + i * 20, 180 + i * 10);
      vp.show();
      doc.project().metadata.name = "Concurrent Edit " + std::to_string(i);
      iota::engine::FrameTiming t;
      t.dt = 1.0f / 30.0f;
      t.totalTimeSec = i * 0.05;
      t.playAccumTimeSec = t.totalTimeSec;
      previewHost.renderFrame(doc.project(), audio, t, 320, 180);
      vp.repaint();
      QCoreApplication::processEvents();
      vp.hide();
      QCoreApplication::processEvents();
    }

    if (runner.isRunning()) {
      loop.exec();
    }
    runner.waitForFinished();

    std::error_code ec;
    const auto fileSize = std::filesystem::exists(tmpOut, ec) ? std::filesystem::file_size(tmpOut, ec) : 0;
    std::filesystem::remove(tmpOut, ec);

    if (!exportOk || fileSize < 1024) {
      std::cerr << "Phase 2 validation failed: concurrent export ok=" << exportOk
                << " size=" << fileSize << " msg=" << exportMsg.toStdString() << "\n";
      previewHost.shutdown();
      return 1;
    }
  }
#endif

  previewHost.shutdown();
  std::cout << "iota_studio_qt Phase 2 validation passed (hierarchy + inspector + hidden MCP PNG + concurrent export)\n";
  return 0;
}

int runPhase3ValidationTest(iota::studio_qt::ThemeManager& theme) {
  // 1. SoundKeysWidget render & live stats update
  iota::editor_core::DocumentStore doc(32);
  doc.resetProject(iota::model::createStarterProject(), {}, false);
  auto skEl = iota::model::createDefaultElement(iota::model::ElementType::SoundKeys);
  iota::model::assignFreshElementId(doc.project(), skEl);
  doc.project().compositions[0].elements.push_back(std::move(skEl));

  iota::editor_core::ElementSelection sel;
  sel.selectSingleElement(0, static_cast<int>(doc.project().compositions[0].elements.size()) - 1);

  iota::studio_qt::SoundKeysWidget skWidget(&doc.project(), &sel);
  skWidget.setSurfaceTokens(theme.tokens());
  skWidget.resize(360, 260);
  iota::engine::RenderFrameStats stats;
  stats.soundKeysCeiling = 100.0f;
  stats.soundKeysPeak = 72.0f;
  stats.soundKeysOutputs = {0.8f, 0.45f, 0.2f};
  stats.soundKeysSpectrum.assign(64, 35.0f);
  stats.soundKeysBarFreqsHz.resize(64);
  for (size_t i = 0; i < 64; ++i) stats.soundKeysBarFreqsHz[i] = 40.0f + static_cast<float>(i) * 120.0f;
  skWidget.updateLiveStats(stats);
  QImage skImg(360, 260, QImage::Format_ARGB32_Premultiplied);
  skWidget.render(&skImg);
  if (skImg.isNull()) {
    std::cerr << "Phase 3 validation failed: SoundKeysWidget render null\n";
    return 1;
  }

  // 2. TimelineWidget 24-layer / 60-track stress & paint benchmark + EditCommands
  auto& elems = doc.project().compositions[0].elements;
  while (elems.size() < 24) {
    auto lyr = iota::model::createDefaultElement(iota::model::ElementType::Bars);
    iota::model::assignFreshElementId(doc.project(), lyr);
    elems.push_back(std::move(lyr));
  }
  doc.project().desktopTracks.clear();
  for (int i = 0; i < 60; ++i) {
    iota::model::KeyframeTrack tr;
    tr.compositionIndex = 0;
    tr.elementIndex = i % 24;
    tr.propertyPath = (i < 24) ? "opacity" : ((i < 48) ? "scale" : "rotation");
    tr.valueType = iota::model::KeyframeValueType::Float;
    tr.keyframes.push_back({0.0, 0.2f});
    tr.keyframes.push_back({1.5, 0.9f});
    tr.keyframes.push_back({3.0, 0.4f});
    doc.project().desktopTracks.push_back(std::move(tr));
  }

  iota::audio::AudioEngine audio;
  audio.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 6.0, 44100, 0.3f, "TimelineStress"));
  iota::editor_core::KeyframeSelection ksel;
  iota::editor_core::ClipboardService clip;
  iota::studio_qt::TimelineWidget tl(&doc.project(), &audio, &sel, &ksel, &clip);
  tl.setSurfaceTokens(theme.tokens());
  tl.resize(1280, 260);
  tl.refreshFromProject();
  tl.setPlaybackState(1.25, 60);

  QImage tlImg(1280, 260, QImage::Format_ARGB32_Premultiplied);
  tl.renderCanvasTo(tlImg);  // warm waveform cache
  QElapsedTimer timer;
  timer.start();
  constexpr int kIters = 10;
  for (int i = 0; i < kIters; ++i) {
    tl.setPlaybackState(0.5 + i * 0.2, 60);
    tl.renderCanvasTo(tlImg);
  }
  const double avgPaintMs = static_cast<double>(timer.nsecsElapsed()) / (1e6 * kIters);
  if (avgPaintMs >= 50.0) {
    std::cerr << "Phase 3 validation failed: TimelineWidget avg paint too slow: " << avgPaintMs << " ms\n";
    return 1;
  }

  // Timeline edit command round-trips
  ksel.selectedKeys = {{0, 0}, {0, 1}};
  ksel.syncPrimaryKeyFromSelection();
  if (!iota::editor_core::edits::applyEasyEase(doc.project(), ksel, iota::model::KeyframeEasing::EaseInOut).mutated) {
    std::cerr << "Phase 3 validation failed: applyEasyEase\n";
    return 1;
  }
  (void)iota::editor_core::edits::copyKeyframes(doc.project(), ksel, clip);
  if (!clip.hasKeyframes()) {
    std::cerr << "Phase 3 validation failed: copyKeyframes\n";
    return 1;
  }
  sel.selectSingleElement(0, 0);
  if (!iota::editor_core::edits::pasteKeyframes(doc.project(), sel, ksel, clip, 0, 4.0, 60).mutated) {
    std::cerr << "Phase 3 validation failed: pasteKeyframes\n";
    return 1;
  }
  if (!iota::editor_core::edits::deleteKeyframes(doc.project(), ksel).mutated) {
    std::cerr << "Phase 3 validation failed: deleteKeyframes\n";
    return 1;
  }
  if (!iota::editor_core::edits::setWorkAreaBound(doc.project(), false, 0.5, 6.0).mutated ||
      !iota::editor_core::edits::setWorkAreaBound(doc.project(), true, 4.5, 6.0).mutated ||
      !iota::editor_core::edits::addTimelineMarker(doc.project(), 2.0, "Drop").mutated) {
    std::cerr << "Phase 3 validation failed: work area / marker edits\n";
    return 1;
  }

  // 3. Keyframe arm -> auto-key -> disarm bake round-trip
  doc.project().desktopTracks.clear();
  auto& bag = doc.project().compositions[0].elements[0].props;
  bag.setFloat("opacity", 0.35f, 0.0f, 1.0f, "0_general");
  iota::model::KeyframeValueType vt = iota::model::KeyframeValueType::Float;
  const auto v0 = iota::model::readPropertyAsKeyframeValue(bag, "opacity", &vt);
  iota::model::upsertKeyframePreservingEasing(doc.project().desktopTracks, 0, 0, "opacity", vt, 0.0, v0, 0.01);
  iota::model::upsertKeyframePreservingEasing(doc.project().desktopTracks, 0, 0, "opacity", vt, 2.0, 0.85f, 0.01);
  const auto* tr = iota::model::findKeyframeTrack(doc.project().desktopTracks, 0, 0, "opacity");
  if (!tr || tr->keyframes.size() != 2u) {
    std::cerr << "Phase 3 validation failed: stopwatch track arm\n";
    return 1;
  }
  const auto baked = iota::model::evaluateKeyframeTrack(*tr, 1.0);
  iota::model::applyKeyframeValueToPropertyBag(bag, "opacity", baked);
  iota::model::removeKeyframeTrack(doc.project().desktopTracks, 0, 0, "opacity");
  if (std::abs(bag.getFloat("opacity", 0.0f) - 0.6f) > 0.05f) {
    std::cerr << "Phase 3 validation failed: disarm bake value mismatch\n";
    return 1;
  }

  std::cout << "iota_studio_qt Phase 3 validation passed (SoundKeys + Timeline 24L/60T avg="
            << avgPaintMs << "ms + stopwatch bake)\n";
  return 0;
}

int runPhase4ValidationTest(iota::studio_qt::ThemeManager& theme) {
  auto proj = iota::model::createStarterProject();
  iota::audio::AudioEngine audio;
  audio.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 6.0, 44100, 0.35f, "Phase4Test"));
  iota::editor_core::ElementSelection sel;
  iota::editor_core::KeyframeSelection ksel;
  sel.selectSingleElement(0, 0);

  // Seed a keyframe track for GraphEditorWidget
  iota::model::Keyframe k0;
  k0.timeSec = 0.0;
  k0.value = 0.0f;
  iota::model::Keyframe k1;
  k1.timeSec = 2.0;
  k1.value = 1.0f;
  iota::model::upsertKeyframe(proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, k0);
  iota::model::upsertKeyframe(proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, k1);
  ksel.selectSingleKey(0, 0);

  // 1. GraphEditorWidget Value + Speed render & easing preset
  iota::studio_qt::GraphEditorWidget graph(&proj, &sel, &ksel);
  graph.setSurfaceTokens(theme.tokens());
  graph.resize(800, 260);
  graph.fitView();
  QImage valImg(800, 260, QImage::Format_ARGB32_Premultiplied);
  graph.setMode(iota::studio_qt::GraphEditorWidget::GraphMode::Value);
  graph.renderCanvasTo(valImg);
  graph.setMode(iota::studio_qt::GraphEditorWidget::GraphMode::Speed);
  QImage spdImg(800, 260, QImage::Format_ARGB32_Premultiplied);
  graph.renderCanvasTo(spdImg);
  graph.applyEasingToSelection(iota::model::KeyframeEasing::EaseInOut);
  if (proj.desktopTracks[0].keyframes[0].easing != iota::model::KeyframeEasing::EaseInOut) {
    std::cerr << "Phase 4 validation failed: GraphEditorWidget easing preset\n";
    return 1;
  }

  // 2. ShaderEditorWidget + GLSL syntax highlighter + localAssets byte round-trip
  iota::studio_qt::ShaderEditorWidget shaderEd(&proj);
  shaderEd.setSurfaceTokens(theme.tokens());
  if (!shaderEd.createShaderAsset(QStringLiteral("p4_test.glsl"),
                                  QStringLiteral("uniform float u_time;\nvoid main(){ iota_FragColor = vec4(1.0); }\n"))) {
    std::cerr << "Phase 4 validation failed: createShaderAsset\n";
    return 1;
  }
  shaderEd.editor()->setPlainText(QStringLiteral("uniform float u_time;\n// edited\nvoid main(){ iota_FragColor = vec4(0.5); }\n"));
  if (!shaderEd.applyCurrentShader()) {
    std::cerr << "Phase 4 validation failed: applyCurrentShader\n";
    return 1;
  }
  const auto shIt = proj.localAssets.find("p4_test.glsl");
  if (shIt == proj.localAssets.end() || shIt->second.size() < 20) {
    std::cerr << "Phase 4 validation failed: shader asset byte round-trip\n";
    return 1;
  }

  // 3. ScriptEditorWidget + Lua highlighter + sandboxed execution
  iota::studio_qt::ScriptEditorWidget scriptEd(&proj, &audio, &sel);
  scriptEd.setSurfaceTokens(theme.tokens());
  scriptEd.automationEditor()->setPlainText(QStringLiteral("project.addMarker(1.5, 'LuaDrop')\nlog('ok')\n"));
  const auto runRes = scriptEd.runAutomationScript();
  if (!runRes.ok || !runRes.mutated || proj.metadata.markers.empty()) {
    std::cerr << "Phase 4 validation failed: Lua automation script (" << runRes.error << ")\n";
    return 1;
  }

  // 4. DocsWidget population & search filtering
  iota::studio_qt::DocsWidget docs;
  docs.setSurfaceTokens(theme.tokens());
  const int allDocs = docs.visibleEntryCount();
  docs.setFilter(QStringLiteral("SoundKeys"));
  const int filteredDocs = docs.visibleEntryCount();
  if (allDocs < 10 || filteredDocs <= 0 || filteredDocs >= allDocs) {
    std::cerr << "Phase 4 validation failed: DocsWidget counts all=" << allDocs << " filtered=" << filteredDocs << "\n";
    return 1;
  }

  // 5. CommandRegistry search + CommandPaletteDialog + WorkspaceDockManager presets
  iota::editor_core::CommandRegistry reg;
  reg.registerCommand({"timeline.easyEase", "Easy Ease Keyframes", "Timeline", "F9", nullptr, []() {}});
  reg.registerCommand({"view.toggleDocs", "Toggle Documentation", "View", "F1", nullptr, []() {}});
  std::unordered_map<std::string, QString> shortcuts;
  iota::studio_qt::CommandPaletteDialog palette(reg, shortcuts);
  palette.setQuery(QStringLiteral("easy"));
  if (palette.matchCount() != 1) {
    std::cerr << "Phase 4 validation failed: CommandPaletteDialog matchCount=" << palette.matchCount() << "\n";
    return 1;
  }

  QMainWindow dummyMain;
  iota::studio_qt::WorkspaceDockManager ws(&dummyMain);
  ws.setCentralWidget(new QWidget(&dummyMain), QStringLiteral("Viewport"));
  ws.setSurfaceTokens(theme.tokens());
  ws.registerPanel(QStringLiteral("project"), QStringLiteral("Project"), new QWidget(&dummyMain), Qt::LeftDockWidgetArea, true);
  ws.registerPanel(QStringLiteral("assets"), QStringLiteral("Assets"), new QWidget(&dummyMain), Qt::LeftDockWidgetArea, true);
  ws.tabifyPanels(QStringLiteral("project"), QStringLiteral("assets"));
  ws.registerPanel(QStringLiteral("inspector"), QStringLiteral("Inspector"), new QWidget(&dummyMain), Qt::RightDockWidgetArea, true);
  ws.registerPanel(QStringLiteral("soundkeys"), QStringLiteral("SoundKeys"), new QWidget(&dummyMain), Qt::RightDockWidgetArea, true);
  ws.tabifyPanels(QStringLiteral("inspector"), QStringLiteral("soundkeys"));
  ws.registerPanel(QStringLiteral("shader_editor"), QStringLiteral("Shader Editor"), new QWidget(&dummyMain), Qt::RightDockWidgetArea, true);
  ws.tabifyPanels(QStringLiteral("soundkeys"), QStringLiteral("shader_editor"));
  ws.registerPanel(QStringLiteral("script_editor"), QStringLiteral("Script Editor"), new QWidget(&dummyMain), Qt::RightDockWidgetArea, true);
  ws.tabifyPanels(QStringLiteral("shader_editor"), QStringLiteral("script_editor"));
  ws.registerPanel(QStringLiteral("docs"), QStringLiteral("Documentation"), new QWidget(&dummyMain), Qt::RightDockWidgetArea, false);
  ws.tabifyPanels(QStringLiteral("script_editor"), QStringLiteral("docs"));
  ws.registerPanel(QStringLiteral("timeline"), QStringLiteral("Timeline"), new QWidget(&dummyMain), Qt::BottomDockWidgetArea, true);
  ws.registerPanel(QStringLiteral("graph_editor"), QStringLiteral("Graph Editor"), new QWidget(&dummyMain), Qt::BottomDockWidgetArea, true);
  ws.tabifyPanels(QStringLiteral("timeline"), QStringLiteral("graph_editor"));
  ws.resetDefaultLayout();
  ws.applyWorkspacePreset(QStringLiteral("Animation"));
  ws.applyWorkspacePreset(QStringLiteral("Shader & Code"));
  ws.resetDefaultLayout();
  const QString tmpWs = QStringLiteral("__p4_validation_tmp__");
  ws.saveCustomWorkspace(tmpWs);
  const bool restored = ws.restoreCustomWorkspace(tmpWs);
  ws.deleteCustomWorkspace(tmpWs);
  if (!restored) {
    std::cerr << "Phase 4 validation failed: WorkspaceDockManager custom save/restore\n";
    return 1;
  }

  // 6. Regression test: ScrubSpinBox inline edit triggering synchronous PropertyInspectorWidget::rebuild()
  {
    iota::studio_qt::PropertyInspectorWidget insp(&proj, &sel);
    insp.setSurfaceTokens(theme.tokens());
    insp.rebuild();
    int rebuiltCount = 0;
    QObject::connect(&insp, &iota::studio_qt::PropertyInspectorWidget::propertyModified,
                     &insp, [&](bool liveOnly, const QString&, bool, bool) {
                       if (!liveOnly) {
                         ++rebuiltCount;
                         insp.rebuild();
                       }
                     });
    auto* spin = insp.findChild<iota::studio_qt::ScrubSpinBox*>();
    if (!spin) {
      std::cerr << "Phase 4 validation failed: no ScrubSpinBox found in PropertyInspectorWidget\n";
      return 1;
    }
    const QPointer<iota::studio_qt::ScrubSpinBox> spinPtr(spin);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(10.0, 10.0), QPointF(10.0, 10.0),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(10.0, 10.0), QPointF(10.0, 10.0),
                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(spin, &press);
    QCoreApplication::sendEvent(spin, &release);
    auto* lineEdit = spin->findChild<QLineEdit*>();
    if (!lineEdit) {
      std::cerr << "Phase 4 validation failed: ScrubSpinBox did not create inline QLineEdit\n";
      return 1;
    }
    const QPointer<QLineEdit> edPtr(lineEdit);
    lineEdit->setText(QString::number(spin->value() + 0.25));
    Q_EMIT lineEdit->editingFinished();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    if (rebuiltCount == 0 || !spinPtr.isNull() || !edPtr.isNull()) {
      std::cerr << "Phase 4 validation failed: ScrubSpinBox deferred-delete regression (rebuilt="
                << rebuiltCount << ")\n";
      return 1;
    }
  }

  std::cout << "iota_studio_qt Phase 4 validation passed (GraphEditor + Shader/Lua editors + Docs "
            << allDocs << " pages + CommandPalette + Workspaces)\n";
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
  QCommandLineOption p2ValOpt(QStringLiteral("phase2-validation-test"), QStringLiteral("Run Phase 2 editing, hidden MCP PNG, and concurrent export validation."));
  QCommandLineOption p3ValOpt(QStringLiteral("phase3-validation-test"), QStringLiteral("Run Phase 3 SoundKeys, Timeline stress/paint benchmark, and stopwatch validation."));
  QCommandLineOption p4ValOpt(QStringLiteral("phase4-validation-test"), QStringLiteral("Run Phase 4 GraphEditor, Shader/Lua editors, Docs, CommandPalette, and Workspaces validation."));
  parser.addOption(smokeOpt);
  parser.addOption(glValOpt);
  parser.addOption(p2ValOpt);
  parser.addOption(p3ValOpt);
  parser.addOption(p4ValOpt);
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
  if (parser.isSet(p2ValOpt)) {
    return runPhase2ValidationTest(theme);
  }
  if (parser.isSet(p3ValOpt)) {
    return runPhase3ValidationTest(theme);
  }
  if (parser.isSet(p4ValOpt)) {
    return runPhase4ValidationTest(theme);
  }

  iota::studio_qt::StudioMainWindow win(theme);
  const QStringList args = parser.positionalArguments();
  if (!args.isEmpty()) {
    win.openProjectFile(iota::core::pathFromUtf8(args.first().toStdString()));
  }
  win.show();
  return app.exec();
}
