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
#include "iota/editor_core/property_schema.hpp"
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
            iota::editor_core::addInlineEffect(project_, fxList, fxType);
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
          iota::editor_core::setInlineEffectEnabled(fxList, fi, fxVis);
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
      if (iota::editor_core::removeInlineEffect(fxList, fxToRemove)) {
        actions.modified = true;
        actions.undoSnapshotNeeded = true;
        actions.editLabel = std::string("Remove ") + ownerLabel + " Effect";
      } else if (iota::editor_core::moveInlineEffect(fxList, fxMoveFrom, fxMoveTo)) {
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

    auto drawElementPresetRow = [&]() {
      const auto presets = iota::editor_core::elementInspectorPresets(el.type);
      if (presets.empty()) return;
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Presets:");
      const float maxWrapX = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      for (const auto& preset : presets) {
        const std::string label(preset.label);
        const float btnW = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + btnW <= maxWrapX) {
          ImGui::SameLine();
        }
        if (ImGui::SmallButton(label.c_str())) {
          bool needSimReset = false;
          if (iota::editor_core::applyElementInspectorPreset(el, preset.id, &needSimReset)) {
            if (needSimReset) {
              renderer_.resetSimulation();
            }
            actions.modified = true;
            actions.undoSnapshotNeeded = true;
            actions.editLabel = std::string(preset.editLabelPrefix) + label;
          }
        }
      }
    };

    if (el.type == iota::model::ElementType::AudioProvider) {
      if (iota::editor_core::needsAudioProviderTemporalUpgrade(el)) {
        if (ImGui::SmallButton("Enable Attack/Release Smoothing")) {
          iota::editor_core::upgradeAudioProviderTemporal(el);
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Attack/Release Smoothing";
        }
      }
      if (iota::editor_core::needsAudioProviderFreqSmoothUpgrade(el)) {
        if (ImGui::SmallButton("Enable Frequency Smoothing")) {
          iota::editor_core::upgradeAudioProviderFreqSmooth(el);
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Frequency Smoothing";
        }
      }
    } else if (el.type == iota::model::ElementType::Bars) {
      if (iota::editor_core::needsBarsCurveHdrUpgrade(el)) {
        if (ImGui::SmallButton("Enable Curve & HDR Controls")) {
          iota::editor_core::upgradeBarsCurveHdr(el);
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
      if (iota::editor_core::needsParticlesParticular3DUpgrade(el)) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Enable Particular 3D Controls")) {
          iota::editor_core::upgradeParticlesParticular3D(el);
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Particular 3D Controls";
        }
      }
      drawElementPresetRow();
    } else if (el.type == iota::model::ElementType::BlurEffect) {
      if (iota::editor_core::needsBlurAdvancedUpgrade(el)) {
        if (ImGui::SmallButton("Enable Advanced Blur Controls")) {
          iota::editor_core::upgradeBlurAdvanced(el);
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Advanced Blur Controls";
        }
      }
    } else if (el.type == iota::model::ElementType::MotionBlurEffect) {
      if (iota::editor_core::needsMotionBlurAdvancedUpgrade(el)) {
        if (ImGui::SmallButton("Enable Advanced Motion Blur Controls")) {
          iota::editor_core::upgradeMotionBlurAdvanced(el);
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
      if (iota::editor_core::needsTextTypographyUpgrade(el)) {
        if (ImGui::SmallButton("Enable Typography Controls")) {
          iota::editor_core::upgradeTextTypography(el);
          actions.modified = true;
          actions.undoSnapshotNeeded = true;
          actions.editLabel = "Enable Typography Controls";
        }
      }
      drawElementPresetRow();
    } else if (el.type == iota::model::ElementType::ShakeEffect) {
      ImGui::TextDisabled("Sapphire S_Shake Parity (Target: composition:0 shakes full canvas below)");
      drawElementPresetRow();
    } else if (el.type == iota::model::ElementType::TwitchEffect) {
      ImGui::TextDisabled("Video Copilot Twitch-style Multi-Operator Audio Glitch (Target: composition:0)");
      drawElementPresetRow();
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
        iota::editor_core::upgradeCompositionHdr(comp);
      };
      if (iota::editor_core::needsCompositionHdrUpgrade(comp)) {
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
      for (const auto& preset : iota::editor_core::compositionHdrPresets()) {
        const std::string label(preset.label);
        const float btnW = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + btnW <= maxWrapX) {
          ImGui::SameLine();
        }
        if (ImGui::SmallButton(label.c_str())) {
          if (iota::editor_core::applyCompositionHdrPreset(comp, preset.id)) {
            actions.modified = true;
            actions.undoSnapshotNeeded = true;
            actions.editLabel = std::string(preset.editLabelPrefix) + label;
          }
        }
      }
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
