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


#include "editor_app.hpp"
#include "editor_app_internal.hpp"

#include "inspector_panel.hpp"
#include "sound_keys_panel.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/engine/builtin_shader_library.hpp"
#include "iota/engine/shader_params.hpp"
#include "iota/engine/video_decoder.hpp"
#include "iota/preset_io/preset_io.hpp"

#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

namespace iota::studio {
void EditorApp::drawInspectorPanel() {
  ImGui::Begin("Inspector");

  if (selectedCompIdx_ < 0 || selectedCompIdx_ >= static_cast<int>(project_.compositions.size())) {
    ImGui::TextDisabled("Select a composition or element in the Hierarchy.");
    ImGui::End();
    return;
  }

  auto& comp = project_.compositions[static_cast<size_t>(selectedCompIdx_)];
  ImGui::Checkbox("Precise Inputs", &preciseNumericInputs_);
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
    ImGui::SetTooltip("Switch sliders to exact numeric text inputs (tip: Ctrl+Click any slider to type a value too)");
  }
  ImGui::SameLine();
  if (ImGui::SmallButton("? Docs")) {
    const iota::model::ElementType targetType =
        (selectedElemIdx_ >= 0 && selectedElemIdx_ < static_cast<int>(comp.elements.size()))
            ? comp.elements[static_cast<size_t>(selectedElemIdx_)].type
            : iota::model::ElementType::Composition;
    openDocsForElement(targetType);
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
    ImGui::SetTooltip("Open Built-in Documentation for the selected layer or composition (F1)");
  }

  ImGui::SameLine();
  {
    const bool inspectingComp = (selectedElemIdx_ < 0);
    char compFxBtn[64];
    std::snprintf(compFxBtn, sizeof(compFxBtn), "Comp FX (%zu)", comp.effects.size());
    if (inspectingComp || !comp.effects.empty()) {
      ImGui::PushStyleColor(ImGuiCol_Button,
                            inspectingComp ? ImVec4(0.18f, 0.50f, 0.72f, 1.0f) : ImVec4(0.16f, 0.34f, 0.46f, 1.0f));
    }
    if (ImGui::SmallButton(compFxBtn)) {
      hierarchyState_.selectComposition(selectedCompIdx_);
      selectedElemIdx_ = -1;
    }
    if (inspectingComp || !comp.effects.empty()) {
      ImGui::PopStyleColor();
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
      ImGui::SetTooltip("Inspect Composition Settings & Inline Composition Effects");
    }
  }

  ImGui::SetNextItemWidth(std::max(100.0f, ImGui::GetContentRegionAvail().x - 28.0f));
  ImGui::InputTextWithHint("##insp_filter", "Filter options...", inspectorFilterBuf_, sizeof(inspectorFilterBuf_));
  ImGui::SameLine();
  if (ImGui::SmallButton("X##clr_insp")) {
    inspectorFilterBuf_[0] = '\0';
  }
  ImGui::Separator();

  const double compStartSec =
      std::max(0.0, static_cast<double>(comp.props.getFloat("startOffsetSec", 0.0f)));
  const double compLocalTimeSec = audio_.currentTimeSeconds() - compStartSec;

  InspectorActions actions;
  actions.showHiddenProperties = showHiddenProps_;
  actions.showRawPropertyKeys = showRawPropertyKeys_;
  actions.preciseNumericInputs = preciseNumericInputs_;
  actions.propertyFilter = inspectorFilterBuf_;
  actions.availableLocalAssets = &project_.localAssets;
  actions.desktopTracks = &project_.desktopTracks;
  actions.separatedVec2Props = &separatedVec2Props_;
  actions.ownerCompIdx = selectedCompIdx_;
  actions.ownerElemIdx = selectedElemIdx_;
  actions.currentLocalTimeSec = std::max(0.0, compLocalTimeSec);
  actions.targetFps = static_cast<double>(currentTargetFps());

  auto drawInlineEffectStack = [&](const char* headerTitle,
                                   const char* popupId,
                                   const char* ownerLabel,
                                   std::vector<iota::model::Element>& fxList,
                                   int idBase,
                                   bool defaultOpen) {
    char hdrTitleBuf[96];
    std::snprintf(hdrTitleBuf, sizeof(hdrTitleBuf), "%s (%zu)###%s_hdr", headerTitle, fxList.size(), popupId);
    const ImGuiTreeNodeFlags hdrFlags = (defaultOpen || !fxList.empty()) ? ImGuiTreeNodeFlags_DefaultOpen : 0;
    if (ImGui::CollapsingHeader(hdrTitleBuf, hdrFlags)) {
      char addBtnBuf[64];
      std::snprintf(addBtnBuf, sizeof(addBtnBuf), "+ Add Effect##%s", popupId);
      if (ImGui::SmallButton(addBtnBuf)) {
        ImGui::OpenPopup(popupId);
      }
      if (ImGui::BeginPopup(popupId)) {
        for (iota::model::ElementType fxType : iota::model::addableEffectTypes()) {
          const std::string fxName(iota::model::elementTypeToString(fxType));
          if (ImGui::MenuItem(fxName.c_str())) {
            auto fx = iota::model::createDefaultElement(fxType);
            iota::model::assignFreshElementId(project_, fx);
            if (fxType == iota::model::ElementType::BlurEffect) {
              fx.props.setInt("sourceCompositionIndex", 0, 0, 16, "1_appearance");
            } else {
              fx.props.setString("TargetImage", "composition:0", "img composition:0", "1_appearance");
              if (fx.props.contains("targetImage")) {
                fx.props.setString("targetImage", "composition:0", "img composition:0", "1_appearance");
              }
              if (fxType == iota::model::ElementType::MirrorEffect) {
                fx.props.setString("blendMode", "Opaque", "_child Alpha PreMulAlpha Screen Add AddAlpha Opaque", "1_appearance");
              }
            }
            fxList.push_back(std::move(fx));
            actions.modified = true;
            actions.undoSnapshotNeeded = true;
            actions.editLabel = std::string("Add ") + ownerLabel + " Effect: " + fxName;
          }
        }
        ImGui::EndPopup();
      }
      ImGui::SameLine();
      ImGui::TextDisabled("auto-targets this %s", ownerLabel);

      int fxToRemove = -1;
      int fxMoveFrom = -1;
      int fxMoveTo = -1;
      for (int fi = 0; fi < static_cast<int>(fxList.size()); ++fi) {
        auto& fx = fxList[static_cast<size_t>(fi)];
        ImGui::PushID(idBase + fi);
        bool fxVis = fx.props.getBool("visible", true);
        if (ImGui::Checkbox("##fx_en", &fxVis)) {
          fx.props.setBool("visible", fxVis, "0_general", "b");
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = std::string(fxVis ? "Enable " : "Disable ") + ownerLabel + " Effect";
        }
        ImGui::SameLine();
        const std::string hdrLbl = fx.displayName + " [" + fx.typeName + "]###fx_hdr_" + std::to_string(fi);
        const bool fxOpen = ImGui::TreeNodeEx(hdrLbl.c_str(), ImGuiTreeNodeFlags_AllowOverlap);
        ImGui::SameLine(std::max(140.0f, ImGui::GetContentRegionAvail().x - 52.0f));
        if (fi > 0 && ImGui::SmallButton("^")) {
          fxMoveFrom = fi;
          fxMoveTo = fi - 1;
        }
        if (fi > 0) ImGui::SameLine();
        if (fi + 1 < static_cast<int>(fxList.size()) && ImGui::SmallButton("v")) {
          fxMoveFrom = fi;
          fxMoveTo = fi + 1;
        }
        if (fi + 1 < static_cast<int>(fxList.size())) ImGui::SameLine();
        if (ImGui::SmallButton("X")) {
          fxToRemove = fi;
        }
        if (fxOpen) {
          InspectorActions fxActions = actions;
          fxActions.desktopTracks = nullptr;
          renderPropertyBagInspector(fx.props, fx.type, fxActions);
          if (fxActions.modified) actions.modified = true;
          if (fxActions.undoSnapshotNeeded) {
            actions.undoSnapshotNeeded = true;
            actions.editLabel = fxActions.editLabel.empty() ? (std::string("Edit ") + ownerLabel + " Effect") : fxActions.editLabel;
          }
          if (fxActions.requestOpenSoundKeysDocs) {
            actions.requestOpenSoundKeysDocs = true;
          }
          auto resolveFxMut = [this, compIdx = actions.ownerCompIdx, elemIdx = actions.ownerElemIdx, fxIdx = fi]() -> iota::model::Element* {
            if (compIdx < 0 || compIdx >= static_cast<int>(project_.compositions.size())) return nullptr;
            auto& compRef = project_.compositions[static_cast<size_t>(compIdx)];
            auto& vec = (elemIdx < 0)
                            ? compRef.effects
                            : (elemIdx < static_cast<int>(compRef.elements.size())
                                   ? compRef.elements[static_cast<size_t>(elemIdx)].effects
                                   : compRef.effects);
            if (elemIdx >= static_cast<int>(compRef.elements.size())) return nullptr;
            if (fxIdx < 0 || fxIdx >= static_cast<int>(vec.size())) return nullptr;
            return &vec[static_cast<size_t>(fxIdx)];
          };
          if (fxActions.requestLocalAssetImport && !fxActions.assetTargetPropName.empty() && window_) {
            static constexpr platform::FileDialogFilter kFilters[] = {
                {"Images (*.png;*.jpg;*.jpeg;*.bmp)", "png;jpg;jpeg;bmp"},
                {"All Files (*.*)", "*"},
            };
            const std::string propName = fxActions.assetTargetPropName;
            platform::requestOpenFile(window_, "Import Image Asset into Effect", kFilters,
                [this, resolveFxMut, propName](std::filesystem::path chosen) {
                  auto* targetFx = resolveFxMut();
                  if (!targetFx) return;
                  auto bytes = readAllBytes(chosen);
                  if (bytes.empty()) return;
                  const std::string fname = iota::core::pathFilenameUtf8(chosen);
                  project_.localAssets[fname] = std::move(bytes);
                  targetFx->props.setString(propName, "local:" + fname, "img", "1_image");
                  renderer_.invalidateLocalAssets();
                  pushUndoState("Import Effect Asset");
                  statusBanner_ = "Bundled asset local:" + fname;
                });
          }
          if (fxActions.requestLocalShaderImport && !fxActions.assetTargetPropName.empty() && window_) {
            static constexpr platform::FileDialogFilter kFilters[] = {
                {"Shaders (*.glsl;*.frag;*.vert;*.fsh;*.vsh;*.fs;*.vs)", "glsl;frag;vert;fsh;vsh;fs;vs"},
                {"All Files (*.*)", "*"},
            };
            const std::string propName = fxActions.assetTargetPropName;
            platform::requestOpenFile(window_, "Import GLSL Shader Asset into Effect", kFilters,
                [this, resolveFxMut, propName](std::filesystem::path chosen) {
                  auto* targetFx = resolveFxMut();
                  if (!targetFx) return;
                  auto bytes = readAllBytes(chosen);
                  if (bytes.empty()) return;
                  const std::string fname = iota::core::pathFilenameUtf8(chosen);
                  project_.localAssets[fname] = std::move(bytes);
                  targetFx->props.setString(propName, "local:" + fname, "etxt", "shader");
                  renderer_.invalidateLocalAssets();
                  pushUndoState("Import Effect Shader");
                  statusBanner_ = "Bundled shader local:" + fname;
                });
          }
          if (fxActions.requestOpenShaderEditor && !fxActions.editShaderTargetProp.empty()) {
            std::string curVal = fx.props.getString(fxActions.editShaderTargetProp, "");
            while (!curVal.empty() && std::isspace(static_cast<unsigned char>(curVal.front()))) curVal.erase(curVal.begin());
            while (!curVal.empty() && std::isspace(static_cast<unsigned char>(curVal.back()))) curVal.pop_back();
            if (curVal.rfind("local:", 0) == 0) {
              const std::string fname = curVal.substr(6);
              if (project_.localAssets.find(fname) != project_.localAssets.end()) {
                openShaderInEditor(fname);
              } else {
                statusBanner_ = "Shader asset not found: " + curVal;
              }
            } else {
              const bool isVert = (fxActions.editShaderTargetProp == "shaderVertex");
              const std::string base = isVert ? "custom_vert" : "custom_frag";
              const std::string ext = isVert ? ".vert" : ".glsl";
              std::string fname = base + ext;
              for (int idx = 2; project_.localAssets.find(fname) != project_.localAssets.end(); ++idx) {
                fname = base + "_" + std::to_string(idx) + ext;
              }
              std::string seedSrc = curVal;
              if (seedSrc.empty()) {
                seedSrc = isVert
                              ? "#version 450 core\nlayout(location = 0) in vec3 a_pos;\nlayout(location = 1) in vec4 a_color;\nlayout(location = 2) in vec2 a_uv;\nuniform mat4 u_projView;\nout vec4 v_color;\nout vec2 v_uv;\nvoid main() {\n  v_color = a_color;\n  v_uv = a_uv;\n  gl_Position = u_projView * vec4(a_pos, 1.0);\n}\n"
                              : "#version 450 core\nin vec2 v_uv;\nin vec4 v_color;\nout vec4 iota_FragColor;\nuniform sampler2D u_texture;\nvoid main() {\n  iota_FragColor = texture(u_texture, v_uv) * v_color;\n}\n";
              }
              std::vector<uint8_t> bytes(seedSrc.begin(), seedSrc.end());
              project_.localAssets[fname] = iota::model::SharedBytes(std::move(bytes));
              fx.props.setString(fxActions.editShaderTargetProp, "local:" + fname, "etxt", "shader");
              renderer_.invalidateLocalAssets();
              pushUndoState("Create Effect Shader Asset");
              openShaderInEditor(fname);
            }
          }
          ImGui::TreePop();
        }
        ImGui::PopID();
      }
      if (fxToRemove >= 0 && fxToRemove < static_cast<int>(fxList.size())) {
        fxList.erase(fxList.begin() + fxToRemove);
        actions.modified = true;
        actions.undoSnapshotNeeded = true;
        actions.editLabel = std::string("Remove ") + ownerLabel + " Effect";
      } else if (fxMoveFrom >= 0 && fxMoveTo >= 0 &&
                 fxMoveFrom < static_cast<int>(fxList.size()) &&
                 fxMoveTo < static_cast<int>(fxList.size())) {
        std::swap(fxList[static_cast<size_t>(fxMoveFrom)], fxList[static_cast<size_t>(fxMoveTo)]);
        actions.modified = true;
        actions.undoSnapshotNeeded = true;
        actions.editLabel = std::string("Reorder ") + ownerLabel + " Effect";
      }
    }
  };

  if (selectedElemIdx_ >= 0 && selectedElemIdx_ < static_cast<int>(comp.elements.size())) {
    auto& el = comp.elements[static_cast<size_t>(selectedElemIdx_)];
    ImGui::TextWrapped("%s  [%s]", el.displayName.c_str(), el.typeName.c_str());
    char nameBuf[256]{};
    std::snprintf(nameBuf, sizeof(nameBuf), "%s", el.displayName.c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Layer Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText("##LayerName", nameBuf, sizeof(nameBuf))) {
      el.displayName = nameBuf;
      actions.modified = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      actions.undoSnapshotNeeded = true;
      actions.editLabel = "Rename Layer";
    }

    if (el.type == iota::model::ElementType::AudioProvider) {
      const bool missingTemporal =
          !el.props.contains("useAttackRelease") || !el.props.contains("temporalSmooth") ||
          !el.props.contains("attackMs") || !el.props.contains("releaseMs");
      const bool missingFreqSmooth = !el.props.contains("freqSmoothMode");
      if (missingTemporal) {
        if (ImGui::SmallButton("Enable Attack/Release Smoothing")) {
          if (!el.props.contains("useAttackRelease")) el.props.setBool("useAttackRelease", true, "2_temporal", "b");
          if (!el.props.contains("temporalSmooth")) el.props.setFloat("temporalSmooth", 0.5f, 0.0f, 1.0f, "2_temporal");
          if (!el.props.contains("attackMs")) el.props.setFloat("attackMs", 25.0f, 0.0f, 250.0f, "2_temporal");
          if (!el.props.contains("releaseMs")) el.props.setFloat("releaseMs", 150.0f, 0.0f, 1000.0f, "2_temporal");
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Attack/Release Smoothing";
        }
      }
      if (missingFreqSmooth) {
        if (ImGui::SmallButton("Enable Frequency Smoothing")) {
          el.props.setString("freqSmoothMode", "None",
                             "sel None MovingAverage Gaussian SavitzkyGolay",
                             "3_frequencySmooth");
          if (!el.props.contains("freqSmoothRadius")) el.props.setFloat("freqSmoothRadius", 2.0f, 0.0f, 8.0f, "3_frequencySmooth");
          if (!el.props.contains("freqSmoothStrength")) el.props.setFloat("freqSmoothStrength", 0.7f, 0.0f, 1.0f, "3_frequencySmooth");
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Frequency Smoothing";
        }
      }
    } else if (el.type == iota::model::ElementType::Bars) {
      if (!el.props.contains("curveInterpolation") || !el.props.contains("curveSubdivisions") ||
          !el.props.contains("hdrIntensity") || !el.props.contains("measureHdrIntensity")) {
        if (ImGui::SmallButton("Enable Curve & HDR Controls")) {
          if (!el.props.contains("curveInterpolation")) {
            el.props.setString("curveInterpolation", "None", "sel None Linear CatmullRom CubicBSpline", "1_bars");
          }
          if (!el.props.contains("curveSubdivisions")) {
            el.props.setInt("curveSubdivisions", 4, 1, 8, "1_bars");
          }
          if (!el.props.contains("hdrIntensity")) {
            el.props.setFloat("hdrIntensity", 1.0f, 0.0f, 16.0f, "1_bars");
          }
          if (!el.props.contains("measureHdrIntensity")) {
            el.props.setMVar("measureHdrIntensity",
                             iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}},
                             "mvarf 0.0 8.0",
                             "1_bars");
          }
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Bars Curve & HDR Controls";
        }
      }
    } else if (el.type == iota::model::ElementType::SoundKeys) {
      ImGui::Separator();
      renderSoundKeysCanvasAndMeters(el, frameStats_, activeSoundKeysRange_, actions, 115.0f);
    } else if (el.type == iota::model::ElementType::Particles) {
      ImGui::TextDisabled("Active: %d particles (%d aux)",
                          frameStats_.activeParticles,
                          frameStats_.activeAuxParticles);
      if (ImGui::SmallButton("Reset Sim")) {
        renderer_.resetSimulation();
      }
      auto upgradeParticularProps = [&]() {
        const auto defEl = iota::model::createDefaultElement(iota::model::ElementType::Particles);
        for (const auto& defItem : defEl.props.items()) {
          if (!el.props.contains(defItem.key)) {
            el.props.items().push_back(defItem);
          }
        }
        el.props.getOrAdd("CountLimit").typeTag = "i 1 50000";
        el.props.getOrAdd("trailLength").typeTag = "f 0.0 5.0";
        el.props.getOrAdd("emitterSizeZ").typeTag = "f 0.0 4000.0";
        el.props.getOrAdd("perspectiveFov").typeTag = "f 15.0 170.0";
        el.props.getOrAdd("cameraDistance").typeTag = "f 80.0 5000.0";
        el.props.getOrAdd("dofFocusDist").typeTag = "f 40.0 5000.0";
        el.props.getOrAdd("sizeOverLife").typeTag =
            "sel Linear FadeInOut EaseOut EaseIn Pulse Constant HoldFadeOut";
        el.props.getOrAdd("opacityOverLife").typeTag =
            "sel FadeInOut Linear EaseOut EaseIn Pulse Constant HoldFadeOut";
        el.props.getOrAdd("SpawnArea").typeTag =
            "_child HorizontalLine Rectangle Point Box3D Sphere Ring Grid LayerMask";
        el.props.getOrAdd("ForceField").typeTag =
            "_child None Vortex Attract Repel TurbulentVortex";
      };
      if (!el.props.contains("turbulenceAffectPos") || !el.props.contains("measurePhysicsTime")) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Enable Particular 3D Controls")) {
          upgradeParticularProps();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Particular 3D Controls";
        }
      }

      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Presets:");
      const float maxWrapX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      auto applyPreset = [&](const char* label, const auto& applyFn) {
        const float btnW = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + btnW <= maxWrapX) {
          ImGui::SameLine();
        }
        if (ImGui::SmallButton(label)) {
          upgradeParticularProps();
          applyFn();
          renderer_.resetSimulation();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = std::string("Apply Particle Preset: ") + label;
        }
      };
      applyPreset("BassNation", [&]() {
        el.props.setString("particleShape", "GlowSphere",
                           "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
        el.props.setFloat("feather", 0.80f, 0.0f, 1.0f, "appearance");
        el.props.setFloat("glowSize", 3.2f, 1.0f, 6.0f, "appearance");
        el.props.setFloat("glowOpacity", 0.42f, 0.0f, 1.0f, "appearance");
        el.props.setFloat("glowFeather", 1.0f, 0.0f, 1.0f, "appearance");
        el.props.setString("blendMode", "Screen", "_child Alpha PreMulAlpha Screen Add AddAlpha", "0_general");
        el.props.setVec2("position", {0.5f, 0.5f}, -1.0f, 1.0f, "0_general");
        el.props.setBool("scaleIsUniform", false, "0_general");
        el.props.setVec2("scale", {0.46f, 0.10f}, 0.0f, 4.0f, "0_general");
        auto& sa = el.props.getOrAdd("SpawnArea");
        sa.value = std::string("Box3D");
        sa.getOrAddChild("vectorRelativeToCenter").value = static_cast<int64_t>(1);
        sa.getOrAddChild("useRandomVectorInstead").value = static_cast<int64_t>(0);
        el.props.setInt("CountLimit", 2500, 1, 50000, "1_overall");
        el.props.setFloat("particlesPerSec", 80.0f, 0.0f, 5000.0f, "1_overall");
        el.props.setMVar("measureEmitRate",
                         iota::model::MVariableFloat{{{"Constant", 1.0f, 0.0f}, {"SoundKeys1", 1.417f, 0.0f}}},
                         "mvarf 0.0 5.0",
                         "1_overall");
        el.props.setMVar("measurePhysicsTime",
                         iota::model::MVariableFloat{{{"Constant", 1.0f, 0.0f}, {"SoundKeys1", 20.0f, 0.0f}}},
                         "mvarf 0.0 25.0",
                         "behaviour");
        el.props.setMVar("MeasureOverallSpeed",
                         iota::model::MVariableFloat{{{"Nothing", 0.0f, 0.0f}}},
                         "_child Nothing Beat TotalTime TrackPosition SoundKeys1 SoundKeys2 SoundKeys3",
                         "behaviour");
        el.props.setFloat("emitterSizeZ", 1000.0f, 0.0f, 4000.0f, "1_overall");
        el.props.setFloat("preRunSec", 3.0f, 0.0f, 10.0f, "1_overall");
        el.props.setBool("mirrorX", true, "1_overall");
        el.props.setBool("mirrorY", false, "1_overall");
        el.props.setFloat("Speed", 240.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("speedRandom", 110.0f, 0.0f, 500.0f, "behaviour");
        el.props.setFloat("directionSpread", 22.0f, 0.0f, 180.0f, "behaviour");
        el.props.setFloat("airResistance", 0.06f, 0.0f, 10.0f, "behaviour");
        el.props.setFloat("lifetime", 8.5f, 0.05f, 20.0f, "behaviour");
        el.props.setFloat("lifetimeRandom", 0.75f, 0.0f, 0.95f, "behaviour");
        el.props.setFloat("particleScale", 2.5f, 0.25f, 16.0f, "appearance");
        el.props.setFloat("sizeRandom", 1.0f, 0.0f, 1.0f, "appearance");
        el.props.setFloat("opacityRandom", 0.35f, 0.0f, 1.0f, "appearance");
        el.props.setString("sizeOverLife", "HoldFadeOut",
                           "sel Linear FadeInOut EaseOut EaseIn Pulse Constant HoldFadeOut", "appearance");
        el.props.setString("opacityOverLife", "Constant",
                           "sel FadeInOut Linear EaseOut EaseIn Pulse Constant HoldFadeOut", "appearance");
        el.props.setFloat("fadeInAndOutTime", 0.375f, 0.0f, 0.5f, "appearance");
        el.props.setFloat("startSize", 1.0f, 0.0f, 20.0f, "appearance");
        el.props.setFloat("fadeInSize", 1.0f, 0.0f, 20.0f, "appearance");
        el.props.setFloat("endSize", 0.0f, 0.0f, 20.0f, "appearance");
        el.props.setColorArgb("color", {255, 255, 255, 255}, "crgba", "1_overall");
        el.props.setColorHsla("ColorFrom", {0.0f, 0.0f, 1.0f, 1.0f}, "appearance");
        el.props.setColorHsla("ColorTo", {0.0f, 0.0f, 1.0f, 1.0f}, "appearance");
        el.props.setBool("useMidColor", false, "appearance");
        el.props.setFloat("colorRandomHue", 0.0f, 0.0f, 1.0f, "appearance");
        el.props.setFloat("orbitalSpinAmp", 20.0f, 0.0f, 200.0f, "behaviour");
        el.props.setFloat("orbitalSpinFreq", 0.5f, 0.0f, 10.0f, "behaviour");
        el.props.setFloat("orbitalSpinFadeIn", 1.0f, 0.0f, 5.0f, "behaviour");
        el.props.setFloat("sideSineWaveFreq", 0.0f, 0.0f, 10.0f, "waveBehaviour");
        el.props.setFloat("sideSineWaveFreqRandom", 0.0f, -10.0f, 10.0f, "waveBehaviour");
        el.props.setFloat("sideSineWaveMag", 0.0f, 0.0f, 10.0f, "waveBehaviour");
        el.props.setFloat("sideSineWaveMagRandom", 0.0f, -10.0f, 10.0f, "waveBehaviour");
        el.props.setVec2("gravity", {0.0f, 0.0f}, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("gravityZ", 0.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("windX", 0.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("windY", 0.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("windZ", -140.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("turbulenceAffectPos", 0.0f, 0.0f, 500.0f, "4_turbulence");
        el.props.setFloat("turbulenceAffectSize", 0.45f, 0.0f, 2.0f, "4_turbulence");
        el.props.setFloat("turbulenceAffectOpacity", 0.0f, 0.0f, 1.0f, "4_turbulence");
        el.props.setFloat("turbulenceScale", 2.0f, 0.1f, 10.0f, "4_turbulence");
        el.props.setFloat("turbulenceEvolution", 1.5f, 0.0f, 5.0f, "4_turbulence");
        el.props.setInt("turbulenceOctaves", 3, 1, 3, "4_turbulence");
        el.props.setFloat("turbulenceFadeIn", 0.5f, 0.0f, 5.0f, "4_turbulence");
        el.props.setString("auxEmitMode", "Off", "sel Off Continuously AtBounce AtDeath", "5_auxSystem");
        el.props.setBool("camera3DEnabled", true, "6_cameraDof");
        el.props.setFloat("perspectiveFov", 64.0f, 15.0f, 170.0f, "1_overall");
        el.props.setFloat("cameraDistance", 680.0f, 80.0f, 5000.0f, "6_cameraDof");
        el.props.setFloat("cameraOrbitYaw", 0.0f, -180.0f, 180.0f, "6_cameraDof");
        el.props.setFloat("cameraOrbitPitch", 0.0f, -85.0f, 85.0f, "6_cameraDof");
        el.props.setFloat("nearCameraFadeOutDistance", 35.0f, 0.0f, 500.0f, "appearance");
        el.props.setBool("dofEnabled", false, "6_cameraDof");
        el.props.setBool("velocityAngle", false, "appearance");
        el.props.setFloat("trailLength", 0.0f, 0.0f, 5.0f, "appearance");
        el.props.setFloat("hdrIntensity", 1.0f, 0.0f, 16.0f, "appearance");
      });
      applyPreset("3D Bokeh", [&]() {
        el.props.setString("particleShape", "BokehRing",
                           "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
        el.props.getOrAdd("SpawnArea").value = std::string("Box3D");
        el.props.setInt("CountLimit", 800, 1, 50000, "1_overall");
        el.props.setFloat("particlesPerSec", 90.0f, 0.0f, 5000.0f, "1_overall");
        el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
        el.props.setFloat("emitterSizeZ", 350.0f, 0.0f, 1000.0f, "1_overall");
        el.props.setFloat("preRunSec", 1.5f, 0.0f, 10.0f, "1_overall");
        el.props.setFloat("Speed", 45.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("airResistance", 0.6f, 0.0f, 10.0f, "behaviour");
        el.props.setFloat("particleScale", 6.0f, 0.25f, 16.0f, "appearance");
        el.props.setFloat("colorRandomHue", 0.15f, 0.0f, 1.0f, "appearance");
        el.props.setFloat("turbulenceAffectPos", 40.0f, 0.0f, 500.0f, "4_turbulence");
        el.props.setString("auxEmitMode", "Off", "sel Off Continuously AtBounce AtDeath", "5_auxSystem");
        el.props.setBool("camera3DEnabled", true, "6_cameraDof");
        el.props.setFloat("cameraDistance", 420.0f, 80.0f, 2000.0f, "6_cameraDof");
        el.props.setBool("dofEnabled", true, "6_cameraDof");
        el.props.setFloat("dofFocusDist", 420.0f, 40.0f, 2000.0f, "6_cameraDof");
        el.props.setFloat("dofAperture", 0.75f, 0.0f, 2.0f, "6_cameraDof");
        el.props.setFloat("hdrIntensity", 2.4f, 0.0f, 16.0f, "appearance");
      });
      applyPreset("Audio Sparks", [&]() {
        el.props.setString("particleShape", "Streaklet",
                           "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
        el.props.getOrAdd("SpawnArea").value = std::string("Ring");
        el.props.setInt("CountLimit", 1500, 1, 50000, "1_overall");
        el.props.setFloat("particlesPerSec", 180.0f, 0.0f, 5000.0f, "1_overall");
        el.props.setMVar("measureEmitRate",
                         iota::model::MVariableFloat{{{"Constant", 0.25f, 0.0f}, {"Beat", 3.0f, 0.0f}}},
                         "mvarf 0.0 5.0",
                         "1_overall");
        el.props.setFloat("trailLength", 1.6f, 0.0f, 5.0f, "appearance");
        el.props.setFloat("Speed", 240.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("speedRandom", 120.0f, 0.0f, 500.0f, "behaviour");
        el.props.setFloat("airResistance", 1.8f, 0.0f, 10.0f, "behaviour");
        el.props.setVec2("gravity", {0.0f, 120.0f}, -500.0f, 500.0f, "behaviour");
        el.props.setBool("bounceEnabled", true, "behaviour");
        el.props.setFloat("bounceFloorY", 0.88f, 0.0f, 1.2f, "behaviour");
        el.props.setFloat("turbulenceAffectPos", 75.0f, 0.0f, 500.0f, "4_turbulence");
        el.props.setFloat("particleScale", 3.2f, 0.25f, 16.0f, "appearance");
        el.props.setColorHsla("ColorFrom", {0.08f, 1.0f, 0.72f, 1.0f}, "appearance");
        el.props.setColorHsla("ColorTo", {0.98f, 0.95f, 0.55f, 0.0f}, "appearance");
        el.props.setBool("useMidColor", false, "appearance");
        el.props.setFloat("hdrIntensity", 2.8f, 0.0f, 16.0f, "appearance");
      });
      applyPreset("Curl Smoke", [&]() {
        el.props.setString("particleShape", "Sphere",
                           "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
        el.props.setFloat("feather", 0.92f, 0.0f, 1.0f, "appearance");
        el.props.getOrAdd("SpawnArea").value = std::string("Sphere");
        el.props.setInt("CountLimit", 1200, 1, 50000, "1_overall");
        el.props.setFloat("particlesPerSec", 120.0f, 0.0f, 5000.0f, "1_overall");
        el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
        el.props.setFloat("emitterSizeZ", 180.0f, 0.0f, 1000.0f, "1_overall");
        el.props.setFloat("preRunSec", 1.5f, 0.0f, 10.0f, "1_overall");
        el.props.setFloat("lifetime", 3.5f, 0.05f, 20.0f, "behaviour");
        el.props.setFloat("Speed", 35.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("airResistance", 1.1f, 0.0f, 10.0f, "behaviour");
        el.props.setFloat("turbulenceAffectPos", 120.0f, 0.0f, 500.0f, "4_turbulence");
        el.props.setFloat("turbulenceAffectSize", 0.35f, 0.0f, 2.0f, "4_turbulence");
        el.props.setInt("turbulenceOctaves", 3, 1, 3, "4_turbulence");
        el.props.setFloat("particleScale", 7.5f, 0.25f, 16.0f, "appearance");
        el.props.setBool("useMidColor", true, "appearance");
        el.props.setColorHsla("ColorFrom", {0.55f, 0.85f, 0.65f, 0.35f}, "appearance");
        el.props.setColorHsla("ColorMid", {0.72f, 0.85f, 0.55f, 0.28f}, "appearance");
        el.props.setColorHsla("ColorTo", {0.88f, 0.75f, 0.45f, 0.0f}, "appearance");
      });
      applyPreset("Aux Trails", [&]() {
        el.props.setString("particleShape", "GlowSphere",
                           "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
        el.props.setFloat("feather", 0.7f, 0.0f, 1.0f, "appearance");
        el.props.getOrAdd("SpawnArea").value = std::string("Point");
        el.props.setInt("CountLimit", 2500, 1, 50000, "1_overall");
        el.props.setFloat("particlesPerSec", 24.0f, 0.0f, 5000.0f, "1_overall");
        el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
        el.props.setFloat("Speed", 220.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("directionSpread", 140.0f, 0.0f, 180.0f, "behaviour");
        el.props.setVec2("gravity", {0.0f, 110.0f}, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("turbulenceAffectPos", 55.0f, 0.0f, 500.0f, "4_turbulence");
        el.props.setFloat("trailLength", 0.0f, 0.0f, 5.0f, "appearance");
        el.props.setString("auxEmitMode", "Continuously", "sel Off Continuously AtBounce AtDeath", "5_auxSystem");
        el.props.setFloat("auxParticlesPerSec", 28.0f, 0.0f, 60.0f, "5_auxSystem");
        el.props.setFloat("auxLifetime", 0.75f, 0.05f, 5.0f, "5_auxSystem");
        el.props.setFloat("auxSizeScale", 0.55f, 0.1f, 3.0f, "5_auxSystem");
        el.props.setFloat("hdrIntensity", 2.2f, 0.0f, 16.0f, "appearance");
      });
      applyPreset("Layer Emit", [&]() {
        el.props.setString("particleShape", "GlowSphere",
                           "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
        el.props.getOrAdd("SpawnArea").value = std::string("LayerMask");
        el.props.setString("emitterLayer", "", "img composition:0", "1_overall");
        el.props.setInt("CountLimit", 2000, 1, 50000, "1_overall");
        el.props.setFloat("particlesPerSec", 320.0f, 0.0f, 5000.0f, "1_overall");
        el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
        el.props.setFloat("Speed", 55.0f, -500.0f, 500.0f, "behaviour");
        el.props.setFloat("turbulenceAffectPos", 65.0f, 0.0f, 500.0f, "4_turbulence");
        el.props.setFloat("airResistance", 1.4f, 0.0f, 10.0f, "behaviour");
        el.props.setFloat("lifetime", 1.3f, 0.05f, 20.0f, "behaviour");
        el.props.setFloat("particleScale", 2.8f, 0.25f, 16.0f, "appearance");
        el.props.setFloat("hdrIntensity", 2.0f, 0.0f, 16.0f, "appearance");
      });
    } else if (el.type == iota::model::ElementType::BlurEffect) {
      if (!el.props.contains("measureBlurRadius") || !el.props.contains("blurType")) {
        if (ImGui::SmallButton("Enable Advanced Blur Controls")) {
          if (!el.props.contains("measureBlurRadius")) {
            el.props.setMVar("measureBlurRadius",
                             iota::model::MVariableFloat{{{"Nothing", 0.5f, 0.5f}}},
                             "mvarf 0.0 3.0",
                             "2_blur");
          }
          if (!el.props.contains("blurType")) {
            el.props.setString("blurType", "DualKawase",
                               "sel DualKawase Gaussian Radial Directional", "2_blur");
          }
          if (!el.props.contains("blurAngle")) {
            el.props.setFloat("blurAngle", 0.0f, 0.0f, 360.0f, "2_blur");
          }
          if (!el.props.contains("blurCenter")) {
            el.props.setVec2("blurCenter", {0.5f, 0.5f}, 0.0f, 1.0f, "2_blur");
          }
          el.props.getOrAdd("sourceCompositionIndex").typeTag = "i 0 5";
          el.props.getOrAdd("blurRadius").typeTag = "f 0.0 6.0";
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Advanced Blur Controls";
        }
      }
    } else if (el.type == iota::model::ElementType::MotionBlurEffect) {
      if (!el.props.contains("shutterAngle")) {
        if (ImGui::SmallButton("Enable Advanced Motion Blur Controls")) {
          el.props.getOrAdd("motionSource").typeTag = "_child EffectTransform Manual Temporal Hybrid";
          el.props.setFloat("shutterAngle", 180.0f, 0.0f, 720.0f, "2_motionBlur");
          el.props.setFloat("shutterPhase", 0.0f, -0.5f, 0.5f, "2_motionBlur");
          el.props.setInt("blurSamples", 24, 8, 64, "2_motionBlur");
          el.props.setVec2("blurCenter", {0.5f, 0.5f}, 0.0f, 1.0f, "2_motionBlur");
          el.props.setFloat("manualAngle", 0.0f, 0.0f, 360.0f, "2_motionBlur");
          el.props.setFloat("manualDirectional", 0.0f, 0.0f, 0.5f, "2_motionBlur");
          el.props.setFloat("manualZoom", 0.08f, -0.5f, 0.5f, "2_motionBlur");
          el.props.setFloat("manualSpin", 0.0f, -45.0f, 45.0f, "2_motionBlur");
          el.props.setFloat("trailDecayMs", 120.0f, 10.0f, 1000.0f, "2_motionBlur");
          el.props.setString("trailBlend", "Mix", "sel Mix Lighten Screen", "2_motionBlur");
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Advanced Motion Blur Controls";
        }
      }
    } else if (el.type == iota::model::ElementType::Text ||
               el.type == iota::model::ElementType::StatText ||
               el.type == iota::model::ElementType::AppLogo) {
      const char* fontBackendLabel =
          frameStats_.fontUsingDirectWrite
              ? "DirectWrite Unicode"
              : (frameStats_.fontUsingNativeBackend ? "FreeType + HarfBuzz Unicode" : "Fallback Atlas");
      ImGui::TextDisabled("%s | Cached glyphs: %d",
                          fontBackendLabel,
                          frameStats_.cachedGlyphs);
      auto ensureTextProps = [&]() {
        const auto defText = iota::model::createDefaultElement(iota::model::ElementType::Text);
        for (const auto& defItem : defText.props.items()) {
          if (!el.props.contains(defItem.key)) {
            el.props.items().push_back(defItem);
          }
        }
      };
      if (!el.props.contains("outlineWidth")) {
        if (ImGui::SmallButton("Enable Typography Controls")) {
          ensureTextProps();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Typography Controls";
        }
      }
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Presets:");
      const float maxWrapX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      auto applyTextPreset = [&](const char* label, const auto& fn) {
        const float btnW = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + btnW <= maxWrapX) {
          ImGui::SameLine();
        }
        if (ImGui::SmallButton(label)) {
          ensureTextProps();
          fn();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = std::string("Apply Text Preset: ") + label;
        }
      };
      applyTextPreset("Clean Title", [&]() {
        el.props.setString("fontWeight", "Regular", "sel Default Light Regular SemiBold Bold Black", "2_typography");
        el.props.setBool("fontItalic", false, "2_typography", "b");
        el.props.setFloat("letterSpacing", 1.5f, -10.0f, 40.0f, "2_typography");
        el.props.setFloat("outlineWidth", 0.0f, 0.0f, 12.0f, "2_typography");
        el.props.setVec2("shadowOffset", {0.0f, 3.0f}, -40.0f, 40.0f, "2_typography");
        el.props.setColorArgb("shadowColor", {0, 0, 0, 140}, "crgba", "2_typography");
        el.props.setFloat("hdrIntensity", 1.0f, 0.0f, 16.0f, "appearance");
      });
      applyTextPreset("Neon Glow", [&]() {
        el.props.setString("fontWeight", "Bold", "sel Default Light Regular SemiBold Bold Black", "2_typography");
        el.props.setFloat("letterSpacing", 2.0f, -10.0f, 40.0f, "2_typography");
        el.props.setFloat("outlineWidth", 1.5f, 0.0f, 12.0f, "2_typography");
        el.props.setColorArgb("outlineColor", {0, 220, 255, 220}, "crgba", "2_typography");
        el.props.setVec2("shadowOffset", {0.0f, 0.0f}, -40.0f, 40.0f, "2_typography");
        el.props.setColorArgb("color", {220, 250, 255, 255}, "crgba", "appearance");
        el.props.setFloat("hdrIntensity", 2.6f, 0.0f, 16.0f, "appearance");
      });
      applyTextPreset("Bold Outline", [&]() {
        el.props.setString("fontWeight", "Black", "sel Default Light Regular SemiBold Bold Black", "2_typography");
        el.props.setFloat("letterSpacing", 0.5f, -10.0f, 40.0f, "2_typography");
        el.props.setFloat("outlineWidth", 4.0f, 0.0f, 12.0f, "2_typography");
        el.props.setColorArgb("outlineColor", {10, 10, 15, 255}, "crgba", "2_typography");
        el.props.setVec2("shadowOffset", {3.0f, 4.0f}, -40.0f, 40.0f, "2_typography");
        el.props.setColorArgb("shadowColor", {0, 0, 0, 210}, "crgba", "2_typography");
        el.props.setFloat("hdrIntensity", 1.1f, 0.0f, 16.0f, "appearance");
      });
      applyTextPreset("Cinema Wide", [&]() {
        el.props.setString("fontWeight", "Light", "sel Default Light Regular SemiBold Bold Black", "2_typography");
        el.props.setFloat("letterSpacing", 8.0f, -10.0f, 40.0f, "2_typography");
        el.props.setFloat("lineSpacing", 1.25f, 0.6f, 2.5f, "2_typography");
        el.props.setFloat("outlineWidth", 0.0f, 0.0f, 12.0f, "2_typography");
        el.props.setVec2("shadowOffset", {0.0f, 2.0f}, -40.0f, 40.0f, "2_typography");
        el.props.setColorArgb("shadowColor", {0, 0, 0, 160}, "crgba", "2_typography");
        el.props.setFloat("hdrIntensity", 1.2f, 0.0f, 16.0f, "appearance");
      });
    } else if (el.type == iota::model::ElementType::ShakeEffect) {
      ImGui::TextDisabled("Sapphire S_Shake Parity (Target: composition:0 shakes full canvas below)");
      const auto defShake = iota::model::createDefaultElement(iota::model::ElementType::ShakeEffect);
      auto resetShakeToNeutral = [&]() {
        auto& items = el.props.items();
        auto isMotionOrChannelGroup = [](const std::string& g) {
          return g.rfind("2_", 0) == 0 || g.rfind("3_", 0) == 0 ||
                 g.rfind("4_", 0) == 0 || g.rfind("5_", 0) == 0;
        };
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [&](const auto& it) {
                                     return isMotionOrChannelGroup(it.entry.groupTag);
                                   }),
                    items.end());
        for (const auto& defItem : defShake.props.items()) {
          if (isMotionOrChannelGroup(defItem.entry.groupTag)) {
            if (!el.props.contains(defItem.key)) {
              items.push_back(defItem);
            }
          } else if (!el.props.contains(defItem.key)) {
            items.push_back(defItem);
          }
        }
      };
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Presets:");
      const float maxWrapX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      auto applyShakePreset = [&](const char* label, const auto& fn) {
        const float btnW = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + btnW <= maxWrapX) {
          ImGui::SameLine();
        }
        if (ImGui::SmallButton(label)) {
          resetShakeToNeutral();
          fn();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = std::string("Apply Shake Preset: ") + label;
        }
      };
      applyShakePreset("Cinematic Ambient", [&]() {
        el.props.setString("style", "Normal", "sel Normal Twitchy Jumpy", "2_shakeMaster");
        el.props.setFloat("amplitude", 0.24f, 0.0f, 5.0f, "2_shakeMaster");
        el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
        el.props.setFloat("frequency", 0.8f, 0.05f, 30.0f, "2_shakeMaster");
        el.props.setFloat("phase", 1.0f, -100.0f, 100.0f, "2_shakeMaster");
        el.props.setFloat("zDist", 1.0f, 0.15f, 3.0f, "2_shakeMaster");
        el.props.setInt("octaves", 3, 1, 10, "2_shakeMaster");
        el.props.setFloat("xRandAmp", 0.075f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("xRandFreq", 1.0f, 0.1f, 5.0f, "3_axes");
        el.props.setFloat("yRandAmp", 0.083f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("yRandFreq", 1.0f, 0.1f, 5.0f, "3_axes");
        el.props.setFloat("zRandAmp", 0.0f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("tiltRandAmp", 3.2f, 0.0f, 45.0f, "3_axes");
        el.props.setFloat("tiltRandFreq", 0.65f, 0.1f, 5.0f, "3_axes");
        el.props.setFloat("tiltWaveAmp", 2.2f, 0.0f, 45.0f, "3_axes");
        el.props.setFloat("tiltWaveFreq", 0.38f, 0.1f, 5.0f, "3_axes");
        el.props.setFloat("tiltPhase", 2.6f, -20.0f, 20.0f, "3_axes");
        el.props.setBool("motionBlur", false, "5_motionAndCrop", "b");
        el.props.setFloat("moBlurLength", 1.0f, 0.0f, 4.0f, "5_motionAndCrop");
      });
      applyShakePreset("Handheld Drift", [&]() {
        el.props.setFloat("amplitude", 0.25f, 0.0f, 5.0f, "2_shakeMaster");
        el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
        el.props.setFloat("frequency", 1.8f, 0.05f, 30.0f, "2_shakeMaster");
        el.props.setInt("octaves", 2, 1, 10, "2_shakeMaster");
        el.props.setFloat("xRandAmp", 0.12f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("yRandAmp", 0.10f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zRandAmp", 0.04f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("tiltRandAmp", 2.0f, 0.0f, 45.0f, "3_axes");
        el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
        el.props.setFloat("moBlurLength", 0.50f, 0.0f, 4.0f, "5_motionAndCrop");
      });
      applyShakePreset("Bass Impact", [&]() {
        el.props.setFloat("amplitude", 0.05f, 0.0f, 5.0f, "2_shakeMaster");
        el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"SoundKeys1", 1.6f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
        el.props.setFloat("frequency", 9.0f, 0.05f, 30.0f, "2_shakeMaster");
        el.props.setInt("octaves", 4, 1, 10, "2_shakeMaster");
        el.props.setFloat("xRandAmp", 0.20f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("yRandAmp", 0.18f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zRandAmp", 0.12f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("tiltRandAmp", 5.0f, 0.0f, 45.0f, "3_axes");
        el.props.setFloat("twitchAmp", 0.35f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("redAmp", 1.12f, 0.0f, 3.0f, "4_channels");
        el.props.setFloat("blueAmp", 0.88f, 0.0f, 3.0f, "4_channels");
        el.props.setFloat("redPhase", 0.015f, -10.0f, 10.0f, "4_channels");
        el.props.setFloat("bluePhase", -0.015f, -10.0f, 10.0f, "4_channels");
        el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
        el.props.setFloat("moBlurLength", 1.2f, 0.0f, 4.0f, "5_motionAndCrop");
      });
      applyShakePreset("Twitchy Burst", [&]() {
        el.props.setString("style", "Twitchy", "sel Normal Twitchy Jumpy", "2_shakeMaster");
        el.props.setFloat("stillness", 0.70f, 0.0f, 1.0f, "2_shakeMaster");
        el.props.setFloat("twitchFreq", 2.0f, 0.05f, 20.0f, "2_shakeMaster");
        el.props.setFloat("amplitude", 0.55f, 0.0f, 5.0f, "2_shakeMaster");
        el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
        el.props.setFloat("frequency", 12.0f, 0.05f, 30.0f, "2_shakeMaster");
        el.props.setInt("octaves", 4, 1, 10, "2_shakeMaster");
        el.props.setFloat("xRandAmp", 0.22f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("yRandAmp", 0.18f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zRandAmp", 0.10f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("tiltRandAmp", 5.5f, 0.0f, 45.0f, "3_axes");
        el.props.setFloat("twitchAmp", 0.45f, 0.0f, 1.0f, "3_axes");
        el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
        el.props.setFloat("moBlurLength", 1.1f, 0.0f, 4.0f, "5_motionAndCrop");
        el.props.setInt("blurSamples", 20, 4, 48, "5_motionAndCrop");
      });
      applyShakePreset("Jumpy Strobe", [&]() {
        el.props.setString("style", "Jumpy", "sel Normal Twitchy Jumpy", "2_shakeMaster");
        el.props.setFloat("drift", 0.25f, 0.0f, 1.0f, "2_shakeMaster");
        el.props.setFloat("centerBias", 1.5f, 0.0f, 10.0f, "2_shakeMaster");
        el.props.setFloat("amplitude", 0.50f, 0.0f, 5.0f, "2_shakeMaster");
        el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
        el.props.setFloat("frequency", 5.0f, 0.05f, 30.0f, "2_shakeMaster");
        el.props.setInt("octaves", 2, 1, 10, "2_shakeMaster");
        el.props.setFloat("xRandAmp", 0.20f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("yRandAmp", 0.15f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zRandAmp", 0.12f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("tiltRandAmp", 4.0f, 0.0f, 45.0f, "3_axes");
        el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
        el.props.setFloat("moBlurLength", 0.85f, 0.0f, 4.0f, "5_motionAndCrop");
      });
      applyShakePreset("Z-Pump Bounce", [&]() {
        el.props.setFloat("amplitude", 0.85f, 0.0f, 5.0f, "2_shakeMaster");
        el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
        el.props.setFloat("frequency", 4.0f, 0.05f, 30.0f, "2_shakeMaster");
        el.props.setInt("octaves", 2, 1, 10, "2_shakeMaster");
        el.props.setFloat("xRandAmp", 0.06f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("yRandAmp", 0.06f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zRandAmp", 0.15f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zWaveAmp", 0.28f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zWaveFreq", 1.0f, 0.1f, 5.0f, "3_axes");
        el.props.setFloat("tiltRandAmp", 0.0f, 0.0f, 45.0f, "3_axes");
        el.props.setFloat("tiltWaveAmp", 2.5f, 0.0f, 45.0f, "3_axes");
        el.props.setFloat("tiltWaveFreq", 0.5f, 0.1f, 5.0f, "3_axes");
        el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
        el.props.setFloat("moBlurLength", 1.0f, 0.0f, 4.0f, "5_motionAndCrop");
      });
      applyShakePreset("RGB Glitch Twitch", [&]() {
        el.props.setString("style", "Twitchy", "sel Normal Twitchy Jumpy", "2_shakeMaster");
        el.props.setFloat("stillness", 0.55f, 0.0f, 1.0f, "2_shakeMaster");
        el.props.setFloat("twitchFreq", 3.0f, 0.05f, 20.0f, "2_shakeMaster");
        el.props.setFloat("amplitude", 0.55f, 0.0f, 5.0f, "2_shakeMaster");
        el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Beat", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
        el.props.setFloat("frequency", 16.0f, 0.05f, 30.0f, "2_shakeMaster");
        el.props.setInt("octaves", 5, 1, 10, "2_shakeMaster");
        el.props.setFloat("xRandAmp", 0.22f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("yRandAmp", 0.16f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("zRandAmp", 0.10f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("tiltRandAmp", 4.5f, 0.0f, 45.0f, "3_axes");
        el.props.setFloat("twitchAmp", 0.85f, 0.0f, 1.0f, "3_axes");
        el.props.setFloat("redAmp", 1.35f, 0.0f, 3.0f, "4_channels");
        el.props.setFloat("greenAmp", 1.0f, 0.0f, 3.0f, "4_channels");
        el.props.setFloat("blueAmp", 0.70f, 0.0f, 3.0f, "4_channels");
        el.props.setFloat("redPhase", 0.05f, -10.0f, 10.0f, "4_channels");
        el.props.setFloat("bluePhase", -0.05f, -10.0f, 10.0f, "4_channels");
        el.props.setFloat("rgbRandomness", 0.55f, 0.0f, 2.0f, "4_channels");
        el.props.setFloat("rgbFrequency", 8.0f, 0.05f, 30.0f, "4_channels");
        el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
        el.props.setFloat("moBlurLength", 0.80f, 0.0f, 4.0f, "5_motionAndCrop");
      });
    } else if (el.type == iota::model::ElementType::TwitchEffect) {
      ImGui::TextDisabled("Video Copilot Twitch-style Multi-Operator Audio Glitch (Target: composition:0)");
      const auto defTwitch = iota::model::createDefaultElement(iota::model::ElementType::TwitchEffect);
      auto resetTwitchToNeutral = [&]() {
        auto& items = el.props.items();
        auto isTwitchGroup = [](const std::string& g) {
          return g.rfind("2_", 0) == 0 || g.rfind("3_", 0) == 0 ||
                 g.rfind("4_", 0) == 0 || g.rfind("5_", 0) == 0 ||
                 g.rfind("6_", 0) == 0;
        };
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [&](const auto& it) { return isTwitchGroup(it.entry.groupTag); }),
                    items.end());
        for (const auto& defItem : defTwitch.props.items()) {
          if (isTwitchGroup(defItem.entry.groupTag) || !el.props.contains(defItem.key)) {
            if (!el.props.contains(defItem.key)) {
              items.push_back(defItem);
            }
          }
        }
      };
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Presets:");
      const float maxWrapX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      auto applyTwitchPreset = [&](const char* label, const auto& fn) {
        const float btnW = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + btnW <= maxWrapX) {
          ImGui::SameLine();
        }
        if (ImGui::SmallButton(label)) {
          resetTwitchToNeutral();
          fn();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = std::string("Apply Twitch Preset: ") + label;
        }
      };
      applyTwitchPreset("R1 Smooth Slide Up", [&]() {
        el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
        el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
        el.props.setString("twitchMode", "Direct", "sel Direct Random Pulse Stutter Smooth", "2_twitchMaster");
        el.props.setBool("motionBlur", true, "2_twitchMaster", "b");
        el.props.setFloat("moBlurLength", 1.0f, 0.0f, 4.0f, "2_twitchMaster");
        el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
        el.props.setBool("enableScale", true, "3_twitchEnable", "b");
        el.props.setBool("enableLight", false, "3_twitchEnable", "b");
        el.props.setBool("enableColor", false, "3_twitchEnable", "b");
        el.props.setBool("enableBlur", false, "3_twitchEnable", "b");
        el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
        el.props.setString("slideDirection", "Up", "sel Both Horizontal Vertical Diagonal Up Down Left Right CustomAngle", "4_twitchSlideScale");
        el.props.setFloat("slideAmount", 0.25f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setFloat("slideRandomness", 0.0f, 0.0f, 1.0f, "4_twitchSlideScale");
        el.props.setFloat("slideRgbSplit", 0.25f, 0.0f, 2.0f, "4_twitchSlideScale");
        el.props.setFloat("scaleAmount", 0.12f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setString("scaleDirection", "ZoomIn", "sel ZoomIn ZoomOut Both", "4_twitchSlideScale");
        el.props.setFloat("scaleRotation", 0.0f, 0.0f, 45.0f, "4_twitchSlideScale");
        el.props.setFloat("scaleRandomness", 0.0f, 0.0f, 1.0f, "4_twitchSlideScale");
      });
      applyTwitchPreset("Multi-Band (R1/R2/R3)", [&]() {
        el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
        el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"Nothing", 0.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
        el.props.setString("twitchMode", "Random", "sel Direct Random Pulse Stutter Smooth", "2_twitchMaster");
        el.props.setFloat("threshold", 0.30f, 0.0f, 0.95f, "2_twitchMaster");
        el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
        el.props.setBool("enableScale", true, "3_twitchEnable", "b");
        el.props.setBool("enableLight", true, "3_twitchEnable", "b");
        el.props.setBool("enableColor", false, "3_twitchEnable", "b");
        el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
        el.props.setBool("enableSlice", true, "3_twitchEnable", "b");
        el.props.setMVar("measureSlide", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "4_twitchSlideScale");
        el.props.setString("slideDirection", "Up", "sel Both Horizontal Vertical Diagonal Up Down Left Right CustomAngle", "4_twitchSlideScale");
        el.props.setFloat("slideAmount", 0.22f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setFloat("slideRandomness", 0.15f, 0.0f, 1.0f, "4_twitchSlideScale");
        el.props.setFloat("slideRgbSplit", 0.35f, 0.0f, 2.0f, "4_twitchSlideScale");
        el.props.setMVar("measureScale", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "4_twitchSlideScale");
        el.props.setFloat("scaleAmount", 0.16f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setString("scaleDirection", "ZoomIn", "sel ZoomIn ZoomOut Both", "4_twitchSlideScale");
        el.props.setFloat("scaleRotation", 0.0f, 0.0f, 45.0f, "4_twitchSlideScale");
        el.props.setFloat("scaleRandomness", 0.10f, 0.0f, 1.0f, "4_twitchSlideScale");
        el.props.setMVar("measureLight", iota::model::MVariableFloat{{{"SoundKeys2", 1.20f, 0.0f}}}, "mvarf 0.0 5.0", "5_twitchLightColor");
        el.props.setFloat("lightAmount", 0.75f, 0.0f, 3.0f, "5_twitchLightColor");
        el.props.setString("lightBehavior", "Brighten", "sel Brighten Darken Both", "5_twitchLightColor");
        el.props.setFloat("lightRandomness", 0.25f, 0.0f, 1.0f, "5_twitchLightColor");
        el.props.setMVar("measureSlice", iota::model::MVariableFloat{{{"SoundKeys3", 1.30f, 0.0f}}}, "mvarf 0.0 5.0", "6_twitchBlurSlice");
        el.props.setFloat("sliceAmount", 0.30f, 0.0f, 1.0f, "6_twitchBlurSlice");
        el.props.setInt("sliceCount", 22, 2, 96, "6_twitchBlurSlice");
        el.props.setFloat("sliceRandomness", 0.50f, 0.0f, 1.0f, "6_twitchBlurSlice");
      });
      applyTwitchPreset("SoundKeys Bass Glitch", [&]() {
        el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
        el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 1.55f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
        el.props.setFloat("speed", 14.0f, 0.1f, 60.0f, "2_twitchMaster");
        el.props.setString("twitchMode", "Random", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
        el.props.setFloat("threshold", 0.40f, 0.0f, 0.95f, "2_twitchMaster");
        el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
        el.props.setBool("enableScale", true, "3_twitchEnable", "b");
        el.props.setBool("enableLight", true, "3_twitchEnable", "b");
        el.props.setBool("enableColor", false, "3_twitchEnable", "b");
        el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
        el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
        el.props.setFloat("slideAmount", 0.25f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setFloat("slideRgbSplit", 0.45f, 0.0f, 2.0f, "4_twitchSlideScale");
        el.props.setFloat("scaleAmount", 0.22f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setFloat("lightAmount", 0.65f, 0.0f, 3.0f, "5_twitchLightColor");
      });
      applyTwitchPreset("Strobe Impact", [&]() {
        el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
        el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"Beat", 1.85f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
        el.props.setFloat("speed", 18.0f, 0.1f, 60.0f, "2_twitchMaster");
        el.props.setString("twitchMode", "Pulse", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
        el.props.setFloat("threshold", 0.25f, 0.0f, 0.95f, "2_twitchMaster");
        el.props.setBool("enableSlide", false, "3_twitchEnable", "b");
        el.props.setBool("enableScale", true, "3_twitchEnable", "b");
        el.props.setBool("enableLight", true, "3_twitchEnable", "b");
        el.props.setBool("enableColor", false, "3_twitchEnable", "b");
        el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
        el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
        el.props.setFloat("scaleAmount", 0.28f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setString("scaleDirection", "ZoomIn", "sel ZoomIn ZoomOut Both", "4_twitchSlideScale");
        el.props.setFloat("scaleRotation", 2.0f, 0.0f, 45.0f, "4_twitchSlideScale");
        el.props.setFloat("lightAmount", 1.20f, 0.0f, 3.0f, "5_twitchLightColor");
        el.props.setString("lightBehavior", "Both", "sel Brighten Darken Both", "5_twitchLightColor");
        el.props.setString("blurDirection", "RadialZoom", "sel Directional RadialZoom Isotropic", "6_twitchBlurSlice");
        el.props.setFloat("blurAmount", 0.50f, 0.0f, 1.5f, "6_twitchBlurSlice");
      });
      applyTwitchPreset("Cyberpunk Slice", [&]() {
        el.props.setFloat("amount", 0.25f, 0.0f, 5.0f, "2_twitchMaster");
        el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 1.40f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
        el.props.setFloat("speed", 16.0f, 0.1f, 60.0f, "2_twitchMaster");
        el.props.setString("twitchMode", "Stutter", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
        el.props.setFloat("threshold", 0.45f, 0.0f, 0.95f, "2_twitchMaster");
        el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
        el.props.setBool("enableScale", false, "3_twitchEnable", "b");
        el.props.setBool("enableLight", true, "3_twitchEnable", "b");
        el.props.setBool("enableColor", true, "3_twitchEnable", "b");
        el.props.setBool("enableBlur", false, "3_twitchEnable", "b");
        el.props.setBool("enableSlice", true, "3_twitchEnable", "b");
        el.props.setFloat("slideAmount", 0.18f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setString("slideDirection", "Horizontal", "sel Both Horizontal Vertical Diagonal", "4_twitchSlideScale");
        el.props.setFloat("slideRgbSplit", 0.65f, 0.0f, 2.0f, "4_twitchSlideScale");
        el.props.setFloat("colorAmount", 0.65f, 0.0f, 1.0f, "5_twitchLightColor");
        el.props.setString("colorMode", "ChannelSwap", "sel HueShift Tint Invert ChannelSwap", "5_twitchLightColor");
        el.props.setFloat("sliceAmount", 0.42f, 0.0f, 1.0f, "6_twitchBlurSlice");
        el.props.setInt("sliceCount", 24, 2, 96, "6_twitchBlurSlice");
        el.props.setFloat("sliceRgbSplit", 0.75f, 0.0f, 2.0f, "6_twitchBlurSlice");
      });
      applyTwitchPreset("VHS Slip", [&]() {
        el.props.setFloat("amount", 0.35f, 0.0f, 5.0f, "2_twitchMaster");
        el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 0.85f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
        el.props.setFloat("speed", 9.0f, 0.1f, 60.0f, "2_twitchMaster");
        el.props.setString("twitchMode", "Random", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
        el.props.setFloat("threshold", 0.52f, 0.0f, 0.95f, "2_twitchMaster");
        el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
        el.props.setBool("enableScale", false, "3_twitchEnable", "b");
        el.props.setBool("enableLight", false, "3_twitchEnable", "b");
        el.props.setBool("enableColor", true, "3_twitchEnable", "b");
        el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
        el.props.setBool("enableSlice", true, "3_twitchEnable", "b");
        el.props.setString("slideDirection", "Horizontal", "sel Both Horizontal Vertical Diagonal", "4_twitchSlideScale");
        el.props.setFloat("slideAmount", 0.24f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setFloat("slideRgbSplit", 0.55f, 0.0f, 2.0f, "4_twitchSlideScale");
        el.props.setString("colorMode", "HueShift", "sel HueShift Tint Invert ChannelSwap", "5_twitchLightColor");
        el.props.setFloat("colorAmount", 0.35f, 0.0f, 1.0f, "5_twitchLightColor");
        el.props.setFloat("blurAmount", 0.28f, 0.0f, 1.5f, "6_twitchBlurSlice");
        el.props.setFloat("sliceAmount", 0.28f, 0.0f, 1.0f, "6_twitchBlurSlice");
        el.props.setInt("sliceCount", 36, 2, 96, "6_twitchBlurSlice");
      });
      applyTwitchPreset("Subtle Kinetic", [&]() {
        el.props.setFloat("amount", 0.20f, 0.0f, 5.0f, "2_twitchMaster");
        el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 0.55f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
        el.props.setFloat("speed", 6.0f, 0.1f, 60.0f, "2_twitchMaster");
        el.props.setString("twitchMode", "Smooth", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
        el.props.setFloat("threshold", 0.35f, 0.0f, 0.95f, "2_twitchMaster");
        el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
        el.props.setBool("enableScale", true, "3_twitchEnable", "b");
        el.props.setBool("enableLight", true, "3_twitchEnable", "b");
        el.props.setBool("enableColor", false, "3_twitchEnable", "b");
        el.props.setBool("enableBlur", false, "3_twitchEnable", "b");
        el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
        el.props.setFloat("slideAmount", 0.10f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setFloat("slideRgbSplit", 0.15f, 0.0f, 2.0f, "4_twitchSlideScale");
        el.props.setFloat("scaleAmount", 0.12f, 0.0f, 1.5f, "4_twitchSlideScale");
        el.props.setFloat("scaleRotation", 1.5f, 0.0f, 45.0f, "4_twitchSlideScale");
        el.props.setFloat("lightAmount", 0.25f, 0.0f, 3.0f, "5_twitchLightColor");
      });
    }

    iota::model::ensureLayerOpacityProperty(el);
    if (el.type == iota::model::ElementType::CustomShader) {
      auto resolveShaderSrc = [&](const std::string& rawSrc) -> std::string {
        std::string_view sv = rawSrc;
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        if (sv.rfind("local:", 0) == 0) {
          const auto it = project_.localAssets.find(std::string(sv.substr(6)));
          if (it != project_.localAssets.end()) {
            return std::string(reinterpret_cast<const char*>(it->second.data()), it->second.size());
          }
          return {};
        }
        return std::string(sv);
      };
      auto mergedParams =
          iota::engine::parseShaderParamAnnotations(resolveShaderSrc(el.props.getString("shaderFragment")));
      for (auto& vp : iota::engine::parseShaderParamAnnotations(resolveShaderSrc(el.props.getString("shaderVertex")))) {
        bool dup = false;
        for (const auto& fp : mergedParams) {
          if (fp.name == vp.name) {
            dup = true;
            break;
          }
        }
        if (!dup) mergedParams.push_back(std::move(vp));
      }
      if (!mergedParams.empty()) {
        iota::engine::syncShaderParamsToElementProps(el, mergedParams);
      }
    }

    if (el.type == iota::model::ElementType::Video) {
      ImGui::Spacing();
      ImGui::TextUnformatted("Video Media");
      const std::string curVideoPath = el.props.getString("videoPath");
      const bool isLocalVideo = (curVideoPath.rfind("local:", 0) == 0);
      struct VideoMediaDiskCache {
        std::string videoPath;
        std::filesystem::path projectPath;
        std::optional<std::filesystem::path> resolvedDisk;
        uintmax_t diskSize = 0;
        bool diskSizeOk = false;
      };
      static VideoMediaDiskCache sVideoDiskCache;
      if (sVideoDiskCache.videoPath != curVideoPath || sVideoDiskCache.projectPath != document_.currentPath()) {
        sVideoDiskCache.videoPath = curVideoPath;
        sVideoDiskCache.projectPath = document_.currentPath();
        sVideoDiskCache.resolvedDisk =
            (!curVideoPath.empty() && !isLocalVideo)
                ? iota::core::resolvePortableMediaPath(curVideoPath, document_.currentPath())
                : std::nullopt;
        std::error_code szEc;
        sVideoDiskCache.diskSize =
            sVideoDiskCache.resolvedDisk ? std::filesystem::file_size(*sVideoDiskCache.resolvedDisk, szEc) : 0u;
        sVideoDiskCache.diskSizeOk = sVideoDiskCache.resolvedDisk.has_value() && !szEc;
      }
      const auto& resolvedDisk = sVideoDiskCache.resolvedDisk;
      const auto vStatus = renderer_.queryVideoLayerStatus(el.runtimeId());

      if (ImGui::Button("Browse / Relink Video...")) {
        if (window_) {
          static constexpr platform::FileDialogFilter kVideoFilters[] = {
              {"Videos (*.mp4;*.m4v;*.mov;*.webm;*.mkv;*.avi)", "mp4;m4v;mov;webm;mkv;avi"},
              {"All Files (*.*)", "*"},
          };
          const int compIdx = selectedCompIdx_;
          const int elemIdx = selectedElemIdx_;
          platform::requestOpenFile(
              window_,
              "Select Video File",
              kVideoFilters,
              [this, compIdx, elemIdx](std::filesystem::path chosen) {
                if (compIdx < 0 || compIdx >= static_cast<int>(project_.compositions.size())) return;
                auto& elems = project_.compositions[static_cast<size_t>(compIdx)].elements;
                if (elemIdx < 0 || elemIdx >= static_cast<int>(elems.size())) return;
                const std::string chosenUtf8 = iota::core::pathToUtf8(chosen);
                const std::string stored = document_.currentPath().empty()
                                               ? chosenUtf8
                                               : iota::core::makePortableMediaPath(chosenUtf8, document_.currentPath());
                elems[static_cast<size_t>(elemIdx)].props.setString("videoPath", stored, "asset", "1_video");
                renderer_.invalidateLocalAssets();
                pushUndoState("Set Video Source");
                statusBanner_ = "Linked video " + iota::core::pathFilenameUtf8(chosen);
              });
        }
      }

      const bool canEmbed =
          sVideoDiskCache.diskSizeOk && sVideoDiskCache.diskSize > 0u && sVideoDiskCache.diskSize <= (12ull * 1024ull * 1024ull);
      ImGui::SameLine();
      ImGui::BeginDisabled(!canEmbed);
      if (ImGui::Button("Embed Clip (<=12MB)")) {
        auto bytes = readAllBytes(*resolvedDisk);
        if (!bytes.empty()) {
          const std::string fname = iota::core::pathFilenameUtf8(*resolvedDisk);
          project_.localAssets[fname] = std::move(bytes);
          el.props.setString("videoPath", "local:" + fname, "asset", "1_video");
          renderer_.invalidateLocalAssets();
          pushUndoState("Embed Video Clip");
          statusBanner_ = "Embedded video local:" + fname;
        }
      }
      ImGui::EndDisabled();
      if (!canEmbed && resolvedDisk.has_value() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("External clips <= 12 MB can be embedded directly inside .iota project archives.");
      }

      const bool canUseAudio = resolvedDisk.has_value() && (!vStatus || vStatus->hasAudio);
      ImGui::BeginDisabled(!canUseAudio);
      if (ImGui::Button("Use Video Audio as Main Track")) {
        std::string audioErr;
        if (audio_.loadFile(*resolvedDisk, &audioErr)) {
          const std::string diskUtf8 = iota::core::pathToUtf8(*resolvedDisk);
          project_.metadata.audioPath = document_.currentPath().empty()
                                            ? diskUtf8
                                            : iota::core::makePortableMediaPath(diskUtf8, document_.currentPath());
          transport_.resetPlayAccum(0.0);
          audio_.pause();
          renderer_.resetSimulation();
          pushUndoState("Use Video Audio Track");
          statusBanner_ = "Loaded audio from " + iota::core::pathFilenameUtf8(*resolvedDisk);
        } else {
          statusBanner_ = audioErr.empty() ? "No usable audio stream in video" : audioErr;
        }
      }
      ImGui::EndDisabled();

      if (curVideoPath.empty()) {
        ImGui::TextDisabled("Source: (none)");
      } else if (vStatus && vStatus->offline) {
        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                           "MEDIA OFFLINE: %s",
                           vStatus->error.c_str());
      } else if (vStatus && vStatus->open) {
        ImGui::TextDisabled("%dx%d @ %.2f fps  |  %.2fs  |  %s%s",
                            vStatus->width,
                            vStatus->height,
                            vStatus->fps,
                            vStatus->durationSec,
                            vStatus->codecName.c_str(),
                            vStatus->hasAlpha ? " [Alpha]" : "");
      }
    }

    ImGui::Separator();

    const bool layerSupportsEffects =
        (el.type != iota::model::ElementType::AudioProvider &&
         el.type != iota::model::ElementType::SoundKeys &&
         el.type != iota::model::ElementType::Null);
    if (layerSupportsEffects) {
      drawInlineEffectStack("Effect Controls", "##layer_add_fx_popup", "Layer", el.effects, 60000, false);
      ImGui::Separator();
    }

    renderPropertyBagInspector(el.props, el.type, actions);

    if (actions.requestLocalAssetImport && !actions.assetTargetPropName.empty() && window_) {
      static constexpr platform::FileDialogFilter kImageFilters[] = {
          {"Images (*.png;*.jpg;*.jpeg;*.bmp)", "png;jpg;jpeg;bmp"},
          {"All Files (*.*)", "*"},
      };
      static constexpr platform::FileDialogFilter kLrcFilters[] = {
          {"Lyrics (*.lrc;*.yaml;*.yml;*.txt)", "lrc;yaml;yml;txt"},
          {"All Files (*.*)", "*"},
      };
      const int compIdx = selectedCompIdx_;
      const int elemIdx = selectedElemIdx_;
      const std::string propName = actions.assetTargetPropName;
      const bool isLrc = (propName == "lrcAsset");
      const char* dialogTitle = isLrc ? "Import Lyrics (.lrc / .lyricsfile.yaml) into Project" : "Import Image Asset into Preset";
      const std::span<const platform::FileDialogFilter> filterSpan =
          isLrc ? std::span<const platform::FileDialogFilter>(kLrcFilters)
                : std::span<const platform::FileDialogFilter>(kImageFilters);
      platform::requestOpenFile(window_, dialogTitle, filterSpan,
          [this, compIdx, elemIdx, propName](std::filesystem::path chosen) {
            if (compIdx < 0 || compIdx >= static_cast<int>(project_.compositions.size())) return;
            auto& elems = project_.compositions[static_cast<size_t>(compIdx)].elements;
            if (elemIdx < 0 || elemIdx >= static_cast<int>(elems.size())) return;
            auto bytes = readAllBytes(chosen);
            if (bytes.empty()) return;
            const std::string fname = iota::core::pathFilenameUtf8(chosen);
            project_.localAssets[fname] = std::move(bytes);
            elems[static_cast<size_t>(elemIdx)].props.setString(propName, "local:" + fname, "img", "1_image");
            renderer_.invalidateLocalAssets();
            pushUndoState("Import Local Asset");
            statusBanner_ = "Bundled asset local:" + fname;
          });
    }

    if (actions.requestLocalFontImport && !actions.assetTargetPropName.empty() && window_) {
      static constexpr platform::FileDialogFilter kFilters[] = {
          {"Fonts (*.ttf;*.otf;*.ttc)", "ttf;otf;ttc"},
          {"All Files (*.*)", "*"},
      };
      const int compIdx = selectedCompIdx_;
      const int elemIdx = selectedElemIdx_;
      const std::string propName = actions.assetTargetPropName;
      platform::requestOpenFile(window_, "Import TrueType / OpenType Font", kFilters,
          [this, compIdx, elemIdx, propName](std::filesystem::path chosen) {
            if (compIdx < 0 || compIdx >= static_cast<int>(project_.compositions.size())) return;
            auto& elems = project_.compositions[static_cast<size_t>(compIdx)].elements;
            if (elemIdx < 0 || elemIdx >= static_cast<int>(elems.size())) return;
            auto bytes = readAllBytes(chosen);
            if (bytes.empty()) return;
            const std::string fname = iota::core::pathFilenameUtf8(chosen);
            project_.localAssets[fname] = std::move(bytes);
            elems[static_cast<size_t>(elemIdx)].props.setString(propName, "local:" + fname, "passet", "appearance");
            renderer_.invalidateLocalAssets();
            pushUndoState("Import Custom Font");
            statusBanner_ = "Bundled font local:" + fname;
          });
    }

    if (actions.requestLocalShaderImport && !actions.assetTargetPropName.empty() && window_) {
      static constexpr platform::FileDialogFilter kFilters[] = {
          {"Shaders (*.glsl;*.frag;*.vert;*.fsh;*.vsh;*.fs;*.vs)", "glsl;frag;vert;fsh;vsh;fs;vs"},
          {"All Files (*.*)", "*"},
      };
      const int compIdx = selectedCompIdx_;
      const int elemIdx = selectedElemIdx_;
      const std::string propName = actions.assetTargetPropName;
      platform::requestOpenFile(window_, "Import GLSL Shader Asset into Project", kFilters,
          [this, compIdx, elemIdx, propName](std::filesystem::path chosen) {
            if (compIdx < 0 || compIdx >= static_cast<int>(project_.compositions.size())) return;
            auto& elems = project_.compositions[static_cast<size_t>(compIdx)].elements;
            if (elemIdx < 0 || elemIdx >= static_cast<int>(elems.size())) return;
            auto bytes = readAllBytes(chosen);
            if (bytes.empty()) return;
            const std::string fname = iota::core::pathFilenameUtf8(chosen);
            project_.localAssets[fname] = std::move(bytes);
            elems[static_cast<size_t>(elemIdx)].props.setString(propName, "local:" + fname, "etxt", "shader");
            renderer_.invalidateLocalAssets();
            pushUndoState("Import Shader Asset");
            statusBanner_ = "Bundled shader local:" + fname;
          });
    }

    if (actions.requestOpenShaderEditor && !actions.editShaderTargetProp.empty()) {
      std::string curVal = el.props.getString(actions.editShaderTargetProp, "");
      while (!curVal.empty() && std::isspace(static_cast<unsigned char>(curVal.front()))) curVal.erase(curVal.begin());
      while (!curVal.empty() && std::isspace(static_cast<unsigned char>(curVal.back()))) curVal.pop_back();
      if (curVal.rfind("local:", 0) == 0) {
        const std::string fname = curVal.substr(6);
        if (project_.localAssets.find(fname) != project_.localAssets.end()) {
          openShaderInEditor(fname);
        } else {
          statusBanner_ = "Shader asset not found: " + curVal;
        }
      } else {
        const bool isVert = (actions.editShaderTargetProp == "shaderVertex");
        const std::string base = isVert ? "custom_vert" : "custom_frag";
        const std::string ext = isVert ? ".vert" : ".glsl";
        std::string fname = base + ext;
        for (int idx = 2; project_.localAssets.find(fname) != project_.localAssets.end(); ++idx) {
          fname = base + "_" + std::to_string(idx) + ext;
        }
        std::string seedSrc = curVal;
        if (seedSrc.empty()) {
          seedSrc = isVert
                        ? "#version 450 core\n"
                          "layout(location = 0) in vec3 a_pos;\n"
                          "layout(location = 1) in vec4 a_color;\n"
                          "layout(location = 2) in vec2 a_uv;\n"
                          "uniform mat4 u_projView;\n"
                          "out vec4 v_color;\n"
                          "out vec2 v_uv;\n"
                          "void main() {\n"
                          "  v_color = a_color;\n"
                          "  v_uv = a_uv;\n"
                          "  gl_Position = u_projView * vec4(a_pos, 1.0);\n"
                          "}\n"
                        : "#version 450 core\n"
                          "in vec2 v_uv;\n"
                          "in vec4 v_color;\n"
                          "out vec4 iota_FragColor;\n"
                          "uniform sampler2D u_texture;\n"
                          "uniform float u_time;\n"
                          "uniform vec2 u_resolution;\n"
                          "uniform float u_beat;\n"
                          "uniform vec4 u_soundKeys;\n"
                          "void main() {\n"
                          "  iota_FragColor = texture(u_texture, v_uv) * v_color;\n"
                          "}\n";
        }
        project_.localAssets[fname] = std::vector<uint8_t>(seedSrc.begin(), seedSrc.end());
        el.props.setString(actions.editShaderTargetProp, "local:" + fname, "etxt", "shader");
        pushUndoState("Extract Shader to Asset");
        openShaderInEditor(fname);
        statusBanner_ = "Opened local:" + fname + " in Shader Editor";
      }
    }
  } else {
    ImGui::TextWrapped("Composition %d: %s", selectedCompIdx_, comp.displayName.c_str());
    char compNameBuf[256]{};
    std::snprintf(compNameBuf, sizeof(compNameBuf), "%s", comp.displayName.c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Composition Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText("##CompName", compNameBuf, sizeof(compNameBuf))) {
      comp.displayName = iota::core::sanitizeUtf8(compNameBuf);
      actions.modified = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
      actions.undoSnapshotNeeded = true;
      actions.editLabel = "Rename Composition";
    }
    {
      int envIdx = (comp.environmentMode == "Cubemap360") ? 1 : 0;
      static constexpr const char* kEnvChoices[] = {"2D Framebuffer", "360° Cubemap"};
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Render Space");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(160.0f);
      if (ImGui::Combo("##CompEnvMode", &envIdx, kEnvChoices, 2)) {
        comp.environmentMode = (envIdx == 1) ? "Cubemap360" : "2D";
        actions.modified = true;
        actions.undoSnapshotNeeded = true;
        actions.editLabel = "Change Composition Render Space";
      }
      if (comp.environmentMode == "Cubemap360") {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85.0f);
        int fsz = std::clamp(comp.cubemapFaceSize, 128, 2048);
        if (ImGui::InputInt("px##CompCmSz", &fsz, 0, 0)) {
          comp.cubemapFaceSize = std::clamp(fsz, 128, 2048);
          actions.modified = true;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) {
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Resize Cubemap Face";
        }
      }
    }
    if (selectedCompIdx_ == 0) {
      ImGui::TextDisabled("Pipeline: %s | Bloom: %s",
                          frameStats_.hdrPipelineActive ? "HDR16F Float" : "SDR8",
                          frameStats_.bloomActive ? "ON" : "OFF");
      auto ensureHdrProps = [&]() {
        const auto defComp = iota::model::createDefaultComposition(0);
        for (const auto& defItem : defComp.props.items()) {
          if (defItem.entry.groupTag == "3_hdrPost" && !comp.props.contains(defItem.key)) {
            comp.props.items().push_back(defItem);
          }
        }
      };
      if (!comp.props.contains("hdrPipeline")) {
        if (ImGui::SmallButton("Enable HDR & Bloom Controls")) {
          ensureHdrProps();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable HDR & Bloom Controls";
        }
      }
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("HDR Presets:");
      const float maxWrapX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      auto applyHdrPreset = [&](const char* label, const auto& fn) {
        const float btnW = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + btnW <= maxWrapX) {
          ImGui::SameLine();
        }
        if (ImGui::SmallButton(label)) {
          ensureHdrProps();
          fn();
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = std::string("Apply HDR Preset: ") + label;
        }
      };
      applyHdrPreset("Clean SDR", [&]() {
        comp.props.setBool("hdrPipeline", false, "3_hdrPost", "b");
        comp.props.setString("tonemapMode", "None", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
        comp.props.setBool("bloomEnabled", false, "3_hdrPost", "b");
        comp.props.setFloat("exposureEv", 0.0f, -4.0f, 4.0f, "3_hdrPost");
        comp.props.setFloat("contrast", 1.0f, 0.5f, 2.0f, "3_hdrPost");
        comp.props.setFloat("saturation", 1.0f, 0.0f, 2.0f, "3_hdrPost");
        comp.props.setFloat("gamma", 1.0f, 0.4f, 2.5f, "3_hdrPost");
        comp.props.setFloat("vignette", 0.0f, 0.0f, 1.0f, "3_hdrPost");
      });
      applyHdrPreset("ACES Cinema", [&]() {
        comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
        comp.props.setString("tonemapMode", "ACES", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
        comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
        comp.props.setFloat("bloomThreshold", 0.85f, 0.0f, 5.0f, "3_hdrPost");
        comp.props.setFloat("bloomSoftKnee", 0.55f, 0.0f, 1.0f, "3_hdrPost");
        comp.props.setFloat("bloomIntensity", 0.55f, 0.0f, 4.0f, "3_hdrPost");
        comp.props.setFloat("bloomRadius", 0.72f, 0.10f, 0.98f, "3_hdrPost");
        comp.props.setFloat("bloomAnamorphic", 0.0f, 0.0f, 1.0f, "3_hdrPost");
        comp.props.setFloat("contrast", 1.04f, 0.5f, 2.0f, "3_hdrPost");
        comp.props.setFloat("vignette", 0.18f, 0.0f, 1.0f, "3_hdrPost");
      });
      applyHdrPreset("AgX Neon", [&]() {
        comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
        comp.props.setString("tonemapMode", "AgX", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
        comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
        comp.props.setFloat("bloomThreshold", 0.65f, 0.0f, 5.0f, "3_hdrPost");
        comp.props.setFloat("bloomSoftKnee", 0.65f, 0.0f, 1.0f, "3_hdrPost");
        comp.props.setFloat("bloomIntensity", 0.80f, 0.0f, 4.0f, "3_hdrPost");
        comp.props.setFloat("bloomRadius", 0.78f, 0.10f, 0.98f, "3_hdrPost");
        comp.props.setFloat("bloomAnamorphic", 0.0f, 0.0f, 1.0f, "3_hdrPost");
        comp.props.setFloat("saturation", 1.12f, 0.0f, 2.0f, "3_hdrPost");
      });
      applyHdrPreset("Anamorphic Flare", [&]() {
        comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
        comp.props.setString("tonemapMode", "ACES", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
        comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
        comp.props.setFloat("bloomThreshold", 0.95f, 0.0f, 5.0f, "3_hdrPost");
        comp.props.setFloat("bloomIntensity", 0.70f, 0.0f, 4.0f, "3_hdrPost");
        comp.props.setFloat("bloomRadius", 0.85f, 0.10f, 0.98f, "3_hdrPost");
        comp.props.setFloat("bloomAnamorphic", 0.90f, 0.0f, 1.0f, "3_hdrPost");
        comp.props.setColorArgb("bloomTint", {160, 210, 255, 255}, "crgb", "3_hdrPost");
      });
      applyHdrPreset("Audio Pulse Bloom", [&]() {
        comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
        comp.props.setString("tonemapMode", "PBRNeutral", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
        comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
        comp.props.setFloat("bloomThreshold", 0.75f, 0.0f, 5.0f, "3_hdrPost");
        comp.props.setFloat("bloomIntensity", 0.35f, 0.0f, 4.0f, "3_hdrPost");
        comp.props.setMVar("measureBloomIntensity",
                           iota::model::MVariableFloat{{{"SoundKeys1", 1.25f, 0.0f}}},
                           "mvarf 0.0 3.0",
                           "3_hdrPost");
        comp.props.setFloat("bloomRadius", 0.76f, 0.10f, 0.98f, "3_hdrPost");
      });
    }
    ImGui::Separator();

    // --- AE-style Inline Composition Effects Stack ---
    drawInlineEffectStack("Composition Effects", "##comp_add_fx_popup", "Composition", comp.effects, 50000, true);

    ImGui::Separator();
    renderPropertyBagInspector(comp.props, iota::model::ElementType::Composition, actions);
  }

  const double kfTol = iota::model::keyframeTimeToleranceForFps(actions.targetFps);
  const double tSec = std::max(0.0, actions.currentLocalTimeSec);
  auto& targetBag =
      (selectedElemIdx_ >= 0 && selectedElemIdx_ < static_cast<int>(comp.elements.size()))
          ? comp.elements[static_cast<size_t>(selectedElemIdx_)].props
          : comp.props;

  if (!actions.autoKeyProp.empty()) {
    iota::model::upsertKeyframePreservingEasing(
        project_.desktopTracks, selectedCompIdx_, selectedElemIdx_, actions.autoKeyProp,
        actions.keyframeActionType, tSec, actions.keyframeActionValue, kfTol);
  }

  if (!actions.armStopwatchProp.empty()) {
    if (actions.disarmStopwatch) {
      if (const auto* tr = iota::model::findKeyframeTrack(
              project_.desktopTracks, selectedCompIdx_, selectedElemIdx_, actions.armStopwatchProp);
          tr != nullptr && !tr->keyframes.empty()) {
        const auto baked = iota::model::evaluateKeyframeTrack(*tr, tSec);
        iota::model::applyKeyframeValueToPropertyBag(targetBag, actions.armStopwatchProp, baked);
      }
      iota::model::removeKeyframeTrack(
          project_.desktopTracks, selectedCompIdx_, selectedElemIdx_, actions.armStopwatchProp);
      pushUndoState("Clear Keyframes on " + actions.armStopwatchProp);
      statusBanner_ = "Cleared keyframes on " + actions.armStopwatchProp;
    } else {
      iota::model::upsertKeyframePreservingEasing(
          project_.desktopTracks, selectedCompIdx_, selectedElemIdx_, actions.armStopwatchProp,
          actions.keyframeActionType, tSec, actions.keyframeActionValue, kfTol);
      pushUndoState("Animate " + actions.armStopwatchProp);
      statusBanner_ = "Animated " + actions.armStopwatchProp;
    }
  }

  if (!actions.toggleKeyProp.empty()) {
    if (actions.removeKeyAtPlayhead) {
      if (iota::model::removeKeyframeAtTime(
              project_.desktopTracks, selectedCompIdx_, selectedElemIdx_, actions.toggleKeyProp, tSec, kfTol)) {
        pushUndoState("Remove Keyframe");
        statusBanner_ = "Removed keyframe on " + actions.toggleKeyProp;
      }
    } else {
      iota::model::upsertKeyframePreservingEasing(
          project_.desktopTracks, selectedCompIdx_, selectedElemIdx_, actions.toggleKeyProp,
          actions.keyframeActionType, tSec, actions.keyframeActionValue, kfTol);
      pushUndoState("Add Keyframe");
      statusBanner_ = "Keyframed " + actions.toggleKeyProp;
    }
  }

  if (!actions.separateDimProp.empty()) {
    std::string sepKey = std::to_string(selectedCompIdx_) + ":" + std::to_string(selectedElemIdx_) + ":";
    for (char c : actions.separateDimProp) {
      sepKey.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (actions.separateDimEnable) {
      separatedVec2Props_.insert(sepKey);
      (void)iota::model::separateVec2TrackDimensions(
          project_.desktopTracks, targetBag, selectedCompIdx_, selectedElemIdx_, actions.separateDimProp);
      pushUndoState("Separate Dimensions");
      statusBanner_ = "Separated dimensions for " + actions.separateDimProp;
    } else {
      separatedVec2Props_.erase(sepKey);
      (void)iota::model::combineVec2TrackDimensions(
          project_.desktopTracks, targetBag, selectedCompIdx_, selectedElemIdx_, actions.separateDimProp);
      pushUndoState("Combine Dimensions");
      statusBanner_ = "Combined dimensions for " + actions.separateDimProp;
    }
  }

  if (actions.requestSeek) {
    const double gTarget = std::max(0.0, actions.seekTargetLocalSec + compStartSec);
    audio_.seekSeconds(gTarget);
    transport_.resetPlayAccum(gTarget);
    renderer_.resetSimulation();
  }

  if (actions.undoSnapshotNeeded) {
    pushUndoState(actions.editLabel.empty() ? "Modify Property" : actions.editLabel);
  }

  ImGui::End();
}


}  // namespace iota::studio
