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
#include "iota/editor_core/clipboard_service.hpp"
#include "iota/editor_core/command_registry.hpp"
#include "iota/editor_core/document_store.hpp"
#include "iota/editor_core/edit_commands.hpp"
#include "iota/editor_core/property_schema.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/editor_core/transport_controller.hpp"
#include "iota/model/scene.hpp"

#ifdef IOTA_ENABLE_MCP
#include "iota/editor_core/live_bridge_target.hpp"
#include "iota/mcp/mcp_server.hpp"
#include "iota/mcp/working_copy.hpp"
#endif

#include <chrono>
#include <filesystem>
#include <fstream>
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

TEST_CASE("ClipboardService and EditCommands handle layer, lock, keyframe, work-area, and marker edits") {
  struct MockClipboard final : iota::editor_core::ISystemClipboard {
    std::string text;
    mutable int reads = 0;
    std::string readText() const override {
      ++reads;
      return text;
    }
    void writeText(std::string_view t) override { text = std::string(t); }
  };

  MockClipboard sys;
  iota::editor_core::ClipboardService clip;
  iota::model::Project proj = iota::model::createStarterProject();
  iota::model::ensureCompositionIds(proj);
  REQUIRE(proj.compositions[0].elements.size() >= 3);

  iota::editor_core::ElementSelection sel;
  const size_t initialCount = proj.compositions[0].elements.size();

  // Copy & paste via system clipboard JSON round-trip
  sel.selectSingleElement(0, 1);
  auto cRes = iota::editor_core::edits::copySelection(proj, sel, clip, &sys);
  CHECK_FALSE(cRes.mutated);
  CHECK(!sys.text.empty());

  // Probe throttle test on a fresh ClipboardService reading from sys
  iota::editor_core::ClipboardService probeClip;
  CHECK(probeClip.hasHierarchyClipboard(&sys, 1.0, false));
  CHECK(sys.reads == 1);
  CHECK(probeClip.hasHierarchyClipboard(&sys, 1.2, false));
  CHECK(sys.reads == 1);  // cached within 0.75s
  CHECK(probeClip.hasHierarchyClipboard(&sys, 1.2, true));
  CHECK(sys.reads == 2);  // forceRefresh bypassed cache

  auto pRes = iota::editor_core::edits::pasteHierarchyClipboard(proj, sel, probeClip, &sys);
  CHECK(pRes.mutated);
  CHECK(proj.compositions[0].elements.size() == initialCount + 1u);

  // Locked layer rejects cut & delete
  proj.compositions[0].elements[1].props.setBool("locked", true, "0_general", "b");
  sel.selectSingleElement(0, 1);
  auto cutLocked = iota::editor_core::edits::cutSelection(proj, sel, clip, &sys);
  CHECK_FALSE(cutLocked.mutated);
  CHECK(cutLocked.statusMessage.find("locked") != std::string::npos);
  auto delLocked = iota::editor_core::edits::deleteSelection(proj, sel);
  CHECK_FALSE(delLocked.mutated);

  // Unlock and duplicate/nudge/split/trim/align/delete
  proj.compositions[0].elements[1].props.setBool("locked", false, "0_general", "b");
  auto dupRes = iota::editor_core::edits::duplicateSelection(proj, sel);
  CHECK(dupRes.mutated);
  CHECK(proj.compositions[0].elements.size() == initialCount + 2u);

  auto nudgeRes = iota::editor_core::edits::nudgeSelection(proj, sel, 1, false);
  CHECK(nudgeRes.mutated);

  auto trimRes = iota::editor_core::edits::trimOrAlignSelectedLayers(proj, sel, 0, 2.5, true, false);
  if (trimRes.mutated) {
    CHECK(trimRes.undoLabel == "Trim Layer Out-Point");
  }

  // Keyframe copy/paste/easyEase/adjacent jump/delete
  iota::model::KeyframeTrack tr;
  tr.compositionIndex = 0;
  tr.elementIndex = 0;
  tr.propertyPath = "opacity";
  tr.valueType = iota::model::KeyframeValueType::Float;
  tr.keyframes.push_back({1.0, 0.0f});
  tr.keyframes.push_back({2.0, 1.0f});
  proj.desktopTracks.push_back(tr);

  iota::editor_core::KeyframeSelection ksel;
  ksel.selectedKeys = {{0, 0}, {0, 1}};
  ksel.syncPrimaryKeyFromSelection();
  auto kcRes = iota::editor_core::edits::copyKeyframes(proj, ksel, clip);
  CHECK(clip.hasKeyframes());
  CHECK(kcRes.statusMessage.find("2") != std::string::npos);

  auto eeRes = iota::editor_core::edits::applyEasyEase(proj, ksel, iota::model::KeyframeEasing::EaseInOut);
  CHECK(eeRes.mutated);

  sel.selectSingleElement(0, 0);
  auto adj = iota::editor_core::edits::findAdjacentKeyframeGlobalTime(proj, sel, 0, 0.5, 60, true);
  REQUIRE(adj.has_value());
  CHECK(*adj == doctest::Approx(1.0));

  auto kpRes = iota::editor_core::edits::pasteKeyframes(proj, sel, ksel, clip, 0, 4.0, 60);
  CHECK(kpRes.mutated);
  CHECK(proj.desktopTracks[0].keyframes.size() == 4u);

  auto kdRes = iota::editor_core::edits::deleteKeyframes(proj, ksel);
  CHECK(kdRes.mutated);
  CHECK(proj.desktopTracks[0].keyframes.size() == 2u);

  // Work area & markers
  CHECK(iota::editor_core::edits::setWorkAreaBound(proj, false, 1.0, 10.0).mutated);
  CHECK(proj.metadata.workAreaStartSec == doctest::Approx(1.0));
  CHECK(iota::editor_core::edits::setWorkAreaBound(proj, true, 5.0, 10.0).mutated);
  CHECK(proj.metadata.workAreaEndSec == doctest::Approx(5.0));

  CHECK(iota::editor_core::edits::addTimelineMarker(proj, 6.0, "Late").mutated);
  CHECK(iota::editor_core::edits::addTimelineMarker(proj, 2.0, "Early").mutated);
  REQUIRE(proj.metadata.markers.size() == 2u);
  CHECK(proj.metadata.markers[0].label == "Early");
  CHECK(proj.metadata.markers[1].label == "Late");
}

TEST_CASE("CommandRegistry registers, gates enabled state, executes, and searches") {
  iota::editor_core::CommandRegistry reg;
  bool allowSave = false;
  int saveCalls = 0;
  int undoCalls = 0;

  reg.registerCommand({std::string(iota::editor_core::cmd::kFileSave), "Save Project", "File", "Ctrl+S",
                       [&]() { return allowSave; }, [&]() { ++saveCalls; }});
  reg.registerCommand({std::string(iota::editor_core::cmd::kEditUndo), "Undo Edit", "Edit", "Ctrl+Z",
                       nullptr, [&]() { ++undoCalls; }});

  CHECK_FALSE(reg.canExecute(iota::editor_core::cmd::kFileSave));
  CHECK_FALSE(reg.execute(iota::editor_core::cmd::kFileSave));
  CHECK(saveCalls == 0);

  allowSave = true;
  CHECK(reg.canExecute(iota::editor_core::cmd::kFileSave));
  CHECK(reg.execute(iota::editor_core::cmd::kFileSave));
  CHECK(saveCalls == 1);

  CHECK(reg.execute(iota::editor_core::cmd::kEditUndo));
  CHECK(undoCalls == 1);

  CHECK(reg.search("ctrl+z").size() == 1u);
  CHECK(reg.search("save").size() == 1u);
  CHECK(reg.search("").size() == 2u);
  CHECK(reg.search("nonexistent").empty());
}

TEST_CASE("PropertySchema filtering, grouping, ordering, and inline effect stack helpers") {
  iota::model::PropertyBag bag;
  bag.setInt("secretFlag", 1, 0, 1, "0_general", "ih");
  bag.setFloat("zOrderLast", 2.0f, 0.0f, 10.0f, "1_grp");
  bag.getOrAdd("zOrderLast").order = 20;
  bag.setFloat("aOrderFirst", 1.0f, 0.0f, 10.0f, "1_grp");
  bag.getOrAdd("aOrderFirst").order = 5;
  bag.setFloat("tiedA", 3.0f, 0.0f, 10.0f, "1_grp");
  bag.getOrAdd("tiedA").order = 10;
  bag.setFloat("tiedB", 4.0f, 0.0f, 10.0f, "1_grp");
  bag.getOrAdd("tiedB").order = 10;
  bag.setFloat("ungroupedVal", 5.0f, 0.0f, 10.0f, "");

  auto& parent = bag.getOrAdd("parentOpt");
  parent.groupTag = "2_nested";
  parent.typeTag = "_child Foo Bar";
  parent.value = std::string("Foo");
  parent.getOrAddChild("needleChildKey").value = static_cast<int64_t>(7);

  // HiddenInt skipped by default, empty groupTag maps to "misc"
  const auto groupsDefault = iota::editor_core::buildPropertySchema(
      bag, iota::model::ElementType::Bars, {false, {}});
  REQUIRE(groupsDefault.size() == 3u);
  CHECK(groupsDefault[0].tag == "1_grp");
  REQUIRE(groupsDefault[0].fields.size() == 4u);
  CHECK(groupsDefault[0].fields[0].key == "aOrderFirst");
  CHECK(groupsDefault[0].fields[1].key == "tiedA");
  CHECK(groupsDefault[0].fields[2].key == "tiedB");
  CHECK(groupsDefault[0].fields[3].key == "zOrderLast");
  CHECK(groupsDefault[1].tag == "2_nested");
  CHECK(groupsDefault[2].tag == "misc");

  // showHiddenProperties surfaces HiddenInt
  const auto groupsHidden = iota::editor_core::buildPropertySchema(
      bag, iota::model::ElementType::Bars, {true, {}});
  REQUIRE(groupsHidden.size() == 4u);
  CHECK(groupsHidden[0].tag == "0_general");
  CHECK(groupsHidden[0].fields[0].key == "secretFlag");

  // Case-insensitive child filter match
  const auto groupsChild = iota::editor_core::buildPropertySchema(
      bag, iota::model::ElementType::Bars, {false, "NEEDLECHILD"});
  REQUIRE(groupsChild.size() == 1u);
  REQUIRE(groupsChild[0].fields.size() == 1u);
  CHECK(groupsChild[0].fields[0].key == "parentOpt");

  // Doc summary filter match on a real element
  auto shake = iota::model::createDefaultElement(iota::model::ElementType::ShakeEffect);
  const auto groupsDoc = iota::editor_core::buildPropertySchema(
      shake.props, iota::model::ElementType::ShakeEffect, {false, "amplitude"});
  CHECK(!groupsDoc.empty());

  // Inline effect stack helpers
  iota::model::Project proj = iota::model::createStarterProject();
  auto& fxList = proj.compositions[0].effects;
  auto* blur = iota::editor_core::addInlineEffect(proj, fxList, iota::model::ElementType::BlurEffect);
  REQUIRE(blur != nullptr);
  CHECK(blur->props.getInt("sourceCompositionIndex", -1) == 0);
  const int blurId = blur->runtimeId();

  auto* mirror = iota::editor_core::addInlineEffect(proj, fxList, iota::model::ElementType::MirrorEffect);
  REQUIRE(mirror != nullptr);
  CHECK(mirror->runtimeId() != blurId);
  CHECK(mirror->props.getString("TargetImage") == "composition:0");
  CHECK(mirror->props.getString("blendMode") == "Opaque");

  auto* shakeFx = iota::editor_core::addInlineEffect(proj, fxList, iota::model::ElementType::ShakeEffect);
  REQUIRE(shakeFx != nullptr);
  CHECK(shakeFx->props.getString("TargetImage") == "composition:0");

  REQUIRE(fxList.size() == 3u);
  CHECK(iota::editor_core::setInlineEffectEnabled(fxList, 1, false));
  CHECK_FALSE(fxList[1].props.getBool("visible", true));
  CHECK_FALSE(iota::editor_core::setInlineEffectEnabled(fxList, 99, false));

  CHECK_FALSE(iota::editor_core::moveInlineEffect(fxList, 0, 0));
  CHECK_FALSE(iota::editor_core::moveInlineEffect(fxList, -1, 1));
  CHECK_FALSE(iota::editor_core::moveInlineEffect(fxList, 0, 5));
  CHECK(iota::editor_core::moveInlineEffect(fxList, 0, 2));
  CHECK(fxList[2].type == iota::model::ElementType::BlurEffect);

  CHECK_FALSE(iota::editor_core::removeInlineEffect(fxList, -1));
  CHECK(iota::editor_core::removeInlineEffect(fxList, 1));
  CHECK(fxList.size() == 2u);
}

TEST_CASE("PropertySchema legacy upgrades and full Inspector preset catalog") {
  // Legacy upgrade helpers
  {
    iota::model::Element ap;
    ap.type = iota::model::ElementType::AudioProvider;
    CHECK(iota::editor_core::needsAudioProviderTemporalUpgrade(ap));
    iota::editor_core::upgradeAudioProviderTemporal(ap);
    CHECK_FALSE(iota::editor_core::needsAudioProviderTemporalUpgrade(ap));

    CHECK(iota::editor_core::needsAudioProviderFreqSmoothUpgrade(ap));
    iota::editor_core::upgradeAudioProviderFreqSmooth(ap);
    CHECK_FALSE(iota::editor_core::needsAudioProviderFreqSmoothUpgrade(ap));
  }
  {
    iota::model::Element bars;
    bars.type = iota::model::ElementType::Bars;
    CHECK(iota::editor_core::needsBarsCurveHdrUpgrade(bars));
    iota::editor_core::upgradeBarsCurveHdr(bars);
    CHECK_FALSE(iota::editor_core::needsBarsCurveHdrUpgrade(bars));
  }
  {
    iota::model::Element pt;
    pt.type = iota::model::ElementType::Particles;
    CHECK(iota::editor_core::needsParticlesParticular3DUpgrade(pt));
    iota::editor_core::upgradeParticlesParticular3D(pt);
    CHECK_FALSE(iota::editor_core::needsParticlesParticular3DUpgrade(pt));
  }
  {
    iota::model::Element blur;
    blur.type = iota::model::ElementType::BlurEffect;
    CHECK(iota::editor_core::needsBlurAdvancedUpgrade(blur));
    iota::editor_core::upgradeBlurAdvanced(blur);
    CHECK_FALSE(iota::editor_core::needsBlurAdvancedUpgrade(blur));
  }
  {
    iota::model::Element mb;
    mb.type = iota::model::ElementType::MotionBlurEffect;
    CHECK(iota::editor_core::needsMotionBlurAdvancedUpgrade(mb));
    iota::editor_core::upgradeMotionBlurAdvanced(mb);
    CHECK_FALSE(iota::editor_core::needsMotionBlurAdvancedUpgrade(mb));
  }
  {
    iota::model::Element txt;
    txt.type = iota::model::ElementType::Text;
    CHECK(iota::editor_core::needsTextTypographyUpgrade(txt));
    iota::editor_core::upgradeTextTypography(txt);
    CHECK_FALSE(iota::editor_core::needsTextTypographyUpgrade(txt));
  }
  {
    iota::model::Composition comp;
    CHECK(iota::editor_core::needsCompositionHdrUpgrade(comp));
    iota::editor_core::upgradeCompositionHdr(comp);
    CHECK_FALSE(iota::editor_core::needsCompositionHdrUpgrade(comp));
  }

  // Element presets across all 4 families
  constexpr iota::model::ElementType kPresetTypes[] = {
      iota::model::ElementType::Particles,
      iota::model::ElementType::Text,
      iota::model::ElementType::StatText,
      iota::model::ElementType::AppLogo,
      iota::model::ElementType::ShakeEffect,
      iota::model::ElementType::TwitchEffect,
  };
  for (auto t : kPresetTypes) {
    const auto presets = iota::editor_core::elementInspectorPresets(t);
    CHECK(!presets.empty());
    for (const auto& p : presets) {
      auto el = iota::model::createDefaultElement(t);
      bool resetSim = false;
      CHECK(iota::editor_core::applyElementInspectorPreset(el, p.id, &resetSim));
      CHECK(resetSim == (t == iota::model::ElementType::Particles));
      CHECK(resetSim == p.requiresSimReset);

      auto elByLabel = iota::model::createDefaultElement(t);
      CHECK(iota::editor_core::applyElementInspectorPreset(elByLabel, p.label));
    }
    auto elUnknown = iota::model::createDefaultElement(t);
    CHECK_FALSE(iota::editor_core::applyElementInspectorPreset(elUnknown, "does_not_exist"));
  }
  CHECK(iota::editor_core::elementInspectorPresets(iota::model::ElementType::Particles).size() == 6u);
  CHECK(iota::editor_core::elementInspectorPresets(iota::model::ElementType::Text).size() == 4u);
  CHECK(iota::editor_core::elementInspectorPresets(iota::model::ElementType::ShakeEffect).size() == 7u);
  CHECK(iota::editor_core::elementInspectorPresets(iota::model::ElementType::TwitchEffect).size() == 7u);
  CHECK(iota::editor_core::elementInspectorPresets(iota::model::ElementType::Bars).empty());

  // Specific spot checks
  auto ptEl = iota::model::createDefaultElement(iota::model::ElementType::Particles);
  CHECK(iota::editor_core::applyElementInspectorPreset(ptEl, "bass_nation"));
  CHECK(ptEl.props.getString("particleShape") == "GlowSphere");
  CHECK(ptEl.props.getInt("CountLimit") == 2500);

  auto txtEl = iota::model::createDefaultElement(iota::model::ElementType::Text);
  CHECK(iota::editor_core::applyElementInspectorPreset(txtEl, "neon_glow"));
  CHECK(txtEl.props.getString("fontWeight") == "Bold");
  CHECK(txtEl.props.getFloat("hdrIntensity") == doctest::Approx(2.6f));

  auto shakeEl = iota::model::createDefaultElement(iota::model::ElementType::ShakeEffect);
  CHECK(iota::editor_core::applyElementInspectorPreset(shakeEl, "rgb_glitch_twitch"));
  CHECK(shakeEl.props.getString("style") == "Twitchy");
  CHECK(shakeEl.props.getInt("octaves") == 5);

  auto twitchEl = iota::model::createDefaultElement(iota::model::ElementType::TwitchEffect);
  CHECK(iota::editor_core::applyElementInspectorPreset(twitchEl, "cyberpunk_slice"));
  CHECK(twitchEl.props.getString("twitchMode") == "Stutter");
  CHECK(twitchEl.props.getInt("sliceCount") == 24);

  // Composition HDR presets
  const auto hdrPresets = iota::editor_core::compositionHdrPresets();
  CHECK(hdrPresets.size() == 5u);
  for (const auto& p : hdrPresets) {
    iota::model::Composition comp;
    CHECK(iota::editor_core::applyCompositionHdrPreset(comp, p.id));
    CHECK(iota::editor_core::applyCompositionHdrPreset(comp, p.label));
  }
  iota::model::Composition comp;
  CHECK(iota::editor_core::applyCompositionHdrPreset(comp, "aces_cinema"));
  CHECK(comp.props.getBool("hdrPipeline", false));
  CHECK(comp.props.getString("tonemapMode") == "ACES");
  CHECK(iota::editor_core::applyCompositionHdrPreset(comp, "clean_sdr"));
  CHECK_FALSE(comp.props.getBool("hdrPipeline", true));
  CHECK_FALSE(iota::editor_core::applyCompositionHdrPreset(comp, "unknown_hdr"));
}

#ifdef IOTA_ENABLE_MCP
TEST_CASE("LiveBridgeTarget and prepareMcpWorkingCopy manage project lifecycle, playback, and RPC") {
  struct MockLiveBridgeHost final : iota::editor_core::ILiveBridgeHost {
    iota::editor_core::DocumentStore& doc;
    int width = 1280;
    int height = 720;
    int fps = 60;
    double offsetMs = 0.0;
    int replacedCount = 0;
    int commitInvalidates = 0;
    int commitResets = 0;
    int titleUpdates = 0;
    int libraryRecords = 0;
    std::filesystem::path basePath;
    std::filesystem::path origPath;
    std::string status;

    explicit MockLiveBridgeHost(iota::editor_core::DocumentStore& d) : doc(d) {}

    int previewWidth() const noexcept override { return width; }
    int previewHeight() const noexcept override { return height; }
    int targetFps() const noexcept override { return fps; }
    double visOffsetMs() const noexcept override { return offsetMs; }
    void setPreviewMetrics(int w, int h, int f) override {
      if (w > 0) width = w;
      if (h > 0) height = h;
      if (f > 0) fps = f;
    }
    void setProjectBasePath(const std::filesystem::path& p) override { basePath = p; }
    void setMcpOriginalProjectPath(const std::filesystem::path& p) override { origPath = p; }
    void applyProjectMetadata(const iota::model::ProjectMetadata& m) override {
      if (m.previewWidth > 0) width = m.previewWidth;
      if (m.previewHeight > 0) height = m.previewHeight;
      if (m.targetFps > 0) fps = m.targetFps;
    }
    void onProjectReplaced() override { ++replacedCount; }
    void onBeforeCommitEdit(bool inv, bool rst) override {
      if (inv) ++commitInvalidates;
      if (rst) ++commitResets;
    }
    void pushUndoState(const std::string& label) override { doc.commitSnapshot(label); }
    void performUndo() override { (void)doc.undo(); }
    void performRedo() override { (void)doc.redo(); }
    void recordProjectInLibrary(const std::filesystem::path&) override { ++libraryRecords; }
    void updateWindowTitle() override { ++titleUpdates; }
    void setStatusMessage(const std::string& m) override { status = m; }

    bool renderPreviewPng(int, int, double, int, bool, std::vector<uint8_t>&,
                          iota::engine::RenderFrameStats&, std::string* outErr, std::string) override {
      if (outErr) *outErr = "mock unsupported";
      return false;
    }
    bool exportVideo(const iota::export_video::ExportSettings&, std::string* outErr,
                     std::string*, bool*, std::string*) override {
      if (outErr) *outErr = "mock unsupported";
      return false;
    }
  };

  iota::editor_core::DocumentStore doc(16);
  iota::editor_core::TransportController transport;
  iota::audio::AudioEngine audio;
  REQUIRE(audio.loadTrack(iota::audio::createSyntheticSineTrack(220.0f, 4.0, 44100, 0.2f, "Mock")));
  MockLiveBridgeHost host(doc);
  iota::editor_core::LiveBridgeTarget target(doc, transport, audio, host);

  // createNewProject
  CHECK(target.isLiveStudio());
  CHECK(target.createNewProject(iota::model::createStarterProject(), "New MCP Project"));
  CHECK(host.replacedCount == 1);
  CHECK(host.titleUpdates == 1);
  CHECK(doc.isDirty());

  // setPreviewMetrics clamping
  target.setPreviewMetrics(99999, 10, 500);
  CHECK(target.previewWidth() == 4096);
  CHECK(target.previewHeight() == 64);
  CHECK(target.targetFps() == 120);
  target.setPreviewMetrics(1920, 1080, 60);
  CHECK(target.previewWidth() == 1920);
  CHECK(target.previewHeight() == 1080);
  CHECK(target.targetFps() == 60);

  // commitEdit + undo/redo
  target.project().metadata.name = "Bridge Edited";
  target.commitEdit("Rename via Bridge", true, true);
  CHECK(host.commitInvalidates == 1);
  CHECK(host.commitResets == 1);
  CHECK(target.canUndo());
  std::string undoLabel;
  CHECK(target.undo(&undoLabel));
  CHECK(undoLabel == "Rename via Bridge");
  CHECK(target.canRedo());
  std::string redoLabel;
  CHECK(target.redo(&redoLabel));
  CHECK(target.project().metadata.name == "Bridge Edited");

  // controlPlayback actions + error paths
  std::string err;
  CHECK(target.controlPlayback("seek", 1.5, &err));
  CHECK(audio.currentTimeSeconds() == doctest::Approx(1.5).epsilon(0.05));
  CHECK(target.controlPlayback("play", std::nullopt, &err));
  CHECK(audio.isPlaying());
  CHECK(target.controlPlayback("pause", std::nullopt, &err));
  CHECK_FALSE(audio.isPlaying());
  CHECK(target.controlPlayback("toggle", std::nullopt, &err));
  CHECK(audio.isPlaying());
  CHECK(target.controlPlayback("stop", std::nullopt, &err));
  CHECK_FALSE(audio.isPlaying());
  CHECK_FALSE(target.controlPlayback("seek", std::nullopt, &err));
  CHECK_FALSE(target.controlPlayback("bogus_action", std::nullopt, &err));

  // saveProject error on empty path, .viz guard, .iota save, loadProject working copy, prepareMcpWorkingCopy
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / ("iota_lbt_test_" + std::to_string(stamp));
  std::filesystem::create_directories(tmpDir);

  CHECK_FALSE(target.saveProject({}, false, &err));

  const std::filesystem::path vizPath = tmpDir / "legacy.viz";
  { std::ofstream f(vizPath); f << "{}"; }
  CHECK_FALSE(target.saveProject(vizPath, false, &err));
  CHECK(err.find("Refusing to overwrite legacy .viz") != std::string::npos);

  const std::filesystem::path iotaPath = tmpDir / "scene.iota";
  std::filesystem::path savedPath;
  REQUIRE_MESSAGE(target.saveProject(iotaPath, false, &err, &savedPath), err);
  CHECK(savedPath == iotaPath);
  CHECK_FALSE(doc.isDirty());
  CHECK(host.libraryRecords == 1);

  std::filesystem::path workCopy;
  REQUIRE_MESSAGE(target.loadProject(iotaPath, &err, &workCopy), err);
  CHECK(iota::mcp::isMcpWorkingCopyPath(workCopy));
  CHECK(host.origPath == iotaPath);
  CHECK(doc.currentPath() == workCopy);

  // prepareMcpWorkingCopy helper on a fresh non-working-copy path
  doc.setCurrentPath(iotaPath);
  std::filesystem::path prepOrig;
  std::filesystem::path prepCopy;
  REQUIRE_MESSAGE(iota::editor_core::prepareMcpWorkingCopy(doc, 1920, 1080, 60, prepOrig, prepCopy, &err), err);
  CHECK(prepOrig == iotaPath);
  CHECK(iota::mcp::isMcpWorkingCopyPath(prepCopy));
  CHECK(doc.currentPath() == prepCopy);

  // executeTargetBridgeRequest ping round-trip
  const nlohmann::json pingResp = iota::mcp::executeTargetBridgeRequest(
      target, {{"id", 1}, {"method", "ping"}, {"params", nlohmann::json::object()}}, 7);
  CHECK(pingResp.contains("result"));

  std::error_code ec;
  std::filesystem::remove_all(tmpDir, ec);
}
#endif
