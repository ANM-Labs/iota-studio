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

#include "doctest/doctest.h"

#include "iota/audio/audio_decoder.hpp"
#include "iota/audio/audio_engine.hpp"
#include "iota/editor_core/document_store.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/editor_core/transport_controller.hpp"
#include "iota/model/scene.hpp"

#include <chrono>
#include <filesystem>
#include <string>

TEST_CASE("DocumentStore undo/redo, assetsChanged detection, and save/load round-trip") {
  iota::editor_core::DocumentStore store(32);

  int changeEvents = 0;
  bool lastReplaced = false;
  store.setOnChange([&](const iota::editor_core::DocumentChangeInfo& info) {
    ++changeEvents;
    lastReplaced = info.replaced;
  });

  store.resetProject(iota::model::createStarterProject(), {}, false);
  CHECK(changeEvents == 1);
  CHECK(lastReplaced);
  CHECK_FALSE(store.isDirty());
  CHECK_FALSE(store.undoStack().canUndo());

  // Non-asset edit
  store.project().metadata.name = "Renamed";
  store.commitSnapshot("Rename Project");
  CHECK(store.isDirty());
  REQUIRE(store.undoStack().canUndo());

  // Asset edit
  store.project().localAssets["dummy.bin"] = std::vector<uint8_t>{1, 2, 3, 4};
  store.commitSnapshot("Add Asset");

  auto u1 = store.undo();
  CHECK(u1.applied);
  CHECK(u1.assetsChanged);
  CHECK(u1.description == "Add Asset");
  CHECK(store.project().localAssets.find("dummy.bin") == store.project().localAssets.end());

  auto u2 = store.undo();
  CHECK(u2.applied);
  CHECK_FALSE(u2.assetsChanged);
  CHECK(u2.description == "Rename Project");

  auto r1 = store.redo();
  CHECK(r1.applied);
  CHECK_FALSE(r1.assetsChanged);
  CHECK(store.project().metadata.name == "Renamed");

  auto r2 = store.redo();
  CHECK(r2.applied);
  CHECK(r2.assetsChanged);
  CHECK(store.project().localAssets.count("dummy.bin") == 1u);

  // Temp directory save/load round-trip + portable video path normalization
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / ("iota_ec_test_" + std::to_string(stamp));
  std::filesystem::create_directories(tmpDir);
  const std::filesystem::path projPath = tmpDir / "test_project.iota";
  const std::filesystem::path mediaPath = tmpDir / "clip.mp4";

  auto videoEl = iota::model::createDefaultElement(iota::model::ElementType::Video);
  videoEl.props.setString("videoPath", mediaPath.string(), "txt", "1_source");
  store.project().compositions[0].elements.push_back(std::move(videoEl));

  std::string err;
  REQUIRE_MESSAGE(store.saveToFile(projPath, 1920, 1080, 60, &err), err);
  CHECK_FALSE(store.isDirty());
  CHECK(store.currentPath() == projPath);
  CHECK(store.project().metadata.previewWidth == 1920);
  CHECK(store.project().metadata.previewHeight == 1080);
  CHECK(store.project().metadata.targetFps == 60);

  iota::editor_core::DocumentStore loaded;
  REQUIRE_MESSAGE(loaded.loadFromFile(projPath, &err), err);
  CHECK_FALSE(loaded.isDirty());
  CHECK(loaded.project().metadata.name == "Renamed");
  CHECK(loaded.project().localAssets.count("dummy.bin") == 1u);

  std::error_code ec;
  std::filesystem::remove_all(tmpDir, ec);
}

TEST_CASE("SelectionModel element, keyframe, and viewport pin locking semantics") {
  iota::model::Project proj = iota::model::createStarterProject();
  iota::model::ensureCompositionIds(proj);
  REQUIRE(!proj.compositions.empty());
  REQUIRE(proj.compositions[0].elements.size() >= 2);

  iota::editor_core::ElementSelection sel;
  sel.setSelection({{0, 1}, {0, 0}, {0, 1}, {-1, 0}}, 0);
  REQUIRE(sel.selectedElements.size() == 2u);
  CHECK(sel.primaryCompIdx == 0);
  CHECK(sel.primaryElemIdx == 0);
  int sameComp = -1;
  CHECK(sel.allSelectedInSameComp(&sameComp));
  CHECK(sameComp == 0);

  // Add second comp and test multi-comp selection + clamping
  auto comp2 = iota::model::createDefaultComposition(1);
  comp2.id = iota::model::allocateFreshCompositionId(proj);
  comp2.elements.push_back(iota::model::createDefaultElement(iota::model::ElementType::Null));
  proj.compositions.push_back(comp2);

  sel.setSelection({{0, 0}, {1, 0}}, 0);
  CHECK_FALSE(sel.allSelectedInSameComp());

  // Pin viewport to comp 1, verify lock survives fallback change and unpins if deleted
  iota::editor_core::ViewportTargetState vp;
  CHECK(vp.resolveCompositionIndex(proj, 1) == 1);
  vp.viewportCompLocked = true;
  CHECK(vp.resolveCompositionIndex(proj, 0) == 1);

  proj.compositions.pop_back();
  CHECK(vp.resolveCompositionIndex(proj, 0) == 0);
  CHECK_FALSE(vp.viewportCompLocked);

  sel.clampToProject(proj);
  REQUIRE(sel.selectedElements.size() == 1u);
  CHECK(sel.selectedElements[0].compIdx == 0);

  // Empty project clamps cleanly
  proj.compositions.clear();
  sel.clampToProject(proj);
  CHECK(sel.primaryCompIdx == -1);
  CHECK(sel.primaryElemIdx == -1);
  CHECK(sel.selectedElements.empty());

  // KeyframeSelection clamping
  iota::model::KeyframeTrack tr;
  tr.compositionIndex = 0;
  tr.elementIndex = 0;
  tr.keyframes.push_back({0.0, 0.0f});
  tr.keyframes.push_back({1.0, 1.0f});
  proj.desktopTracks.push_back(tr);

  iota::editor_core::KeyframeSelection ksel;
  ksel.selectedKeys = {{0, 1}, {0, 5}, {2, 0}};
  ksel.clampToProject(proj);
  REQUIRE(ksel.selectedKeys.size() == 1u);
  CHECK(ksel.selTrackIdx == 0);
  CHECK(ksel.selKeyIdx == 1);
}

TEST_CASE("TransportController frame stepping, work-area loop, and timecode formatting") {
  iota::editor_core::TransportController transport;
  iota::audio::AudioEngine audio;
  REQUIRE(audio.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 5.0, 44100, 0.25f, "Test")));
  audio.seekSeconds(0.0);

  transport.advanceFrame(0.25f, false);
  CHECK(transport.totalTimeSec() == doctest::Approx(0.25));
  CHECK(transport.playAccumTimeSec() == doctest::Approx(0.0));

  transport.advanceFrame(0.5f, true);
  CHECK(transport.totalTimeSec() == doctest::Approx(0.75));
  CHECK(transport.playAccumTimeSec() == doctest::Approx(0.5));

  const double stepped = transport.stepFrames(audio, 60, 60);
  CHECK(stepped == doctest::Approx(1.0).epsilon(0.02));
  CHECK(transport.playAccumTimeSec() == doctest::Approx(stepped));

  // Clamp at track duration
  CHECK(transport.stepFrames(audio, 6000, 60) == doctest::Approx(audio.durationSeconds()).epsilon(0.01));
  // Clamp at 0
  CHECK(transport.stepFrames(audio, -6000, 60) == doctest::Approx(0.0));

  // Work area loop check
  iota::model::ProjectMetadata meta;
  meta.workAreaStartSec = 0.5;
  meta.workAreaEndSec = 1.5;
  meta.workAreaLoop = true;
  audio.seekSeconds(2.0);
  audio.play();
  const bool looped = transport.enforceWorkAreaLoop(audio, meta);
  CHECK(looped);
  CHECK(audio.currentTimeSeconds() == doctest::Approx(0.5).epsilon(0.05));
  audio.pause();

  CHECK(iota::editor_core::TransportController::formatTimecode(65.5, 60, iota::editor_core::TimecodeFormat::Smpte) == "01:05:30");
  CHECK(iota::editor_core::TransportController::formatTimecode(3661.25, 60, iota::editor_core::TimecodeFormat::Smpte) == "01:01:01:15");
  CHECK(iota::editor_core::TransportController::formatTimecode(12.34, 60, iota::editor_core::TimecodeFormat::Seconds) == "12.34s");
  CHECK(iota::editor_core::TransportController::formatTimecode(2.0, 60, iota::editor_core::TimecodeFormat::Frames) == "120f");
}
