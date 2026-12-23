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

#include "sound_keys_panel.hpp"
#include "platform_desktop.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/engine/builtin_shader_library.hpp"
#include "iota/preset_io/preset_io.hpp"

#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace iota::studio {
void EditorApp::drawMenuBar() {
  if (!ImGui::BeginMainMenuBar()) return;

  if (ImGui::BeginMenu("File")) {
    if (ImGui::MenuItem("Project Manager...\tCtrl+N")) {
      openProjectManagerModal_ = true;
    }
    if (ImGui::MenuItem("Community Templates...")) {
      projectManagerState_.focusCommunityTab = true;
      openProjectManagerModal_ = true;
    }
    if (ImGui::BeginMenu("Templates")) {
      for (const auto& tpl : bundledTemplates_) {
        if (ImGui::MenuItem(tpl.title.c_str())) {
          runOrConfirmUnsaved("Open Template", [this, tpl]() {
            openBundledTemplate(tpl, tpl.title, tpl.defaultWidth, tpl.defaultHeight, tpl.defaultFps, "", false);
          });
        }
        if (!tpl.description.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
          ImGui::SetTooltip("%s", tpl.description.c_str());
        }
      }
      if (!bundledTemplates_.empty()) {
        ImGui::Separator();
      }
      for (const auto& st : iota::preset_io::projectTemplates()) {
        if (ImGui::MenuItem(st.title)) {
          runOrConfirmUnsaved("Open Template", [this, st]() {
            applyCreatedTemplateProject(
                iota::preset_io::createProjectFromTemplate(st.kind, st.title, previewWidth_, previewHeight_, currentTargetFps()),
                false);
          });
        }
        if (st.description && *st.description && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
          ImGui::SetTooltip("%s", st.description);
        }
      }
      ImGui::EndMenu();
    }
    if (ImGui::MenuItem("New Starter Project")) {
      runOrConfirmUnsaved("New Starter Project", [this]() {
        document_.resetProject(iota::model::createStarterProject(), {}, false);
        renderer_.setProjectBasePath({});
        applyProjectMetadata(project_.metadata);
        setSingleSelection(0, 4);
        clearTimelineSelection();
        renderer_.invalidateLocalAssets();
        renderer_.resetSimulation();
        updateWindowTitle();
        statusBanner_ = "Created starter project";
      });
    }
    if (ImGui::MenuItem("Open Project / Preset...\tCtrl+O")) {
      actionOpenPreset();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Save Project\tCtrl+S")) {
      saveCurrentProject();
    }
    if (ImGui::MenuItem("Save Project As (.iota)...\tCtrl+Shift+S")) {
      saveProjectAsDialog("iota");
    }
    if (ImGui::MenuItem("Export Preset (.viz)...")) {
      saveProjectAsDialog("viz");
    }
    if (ImGui::MenuItem("Export Scene JSON (.json)...")) {
      saveProjectAsDialog("json");
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Open Audio Track...")) {
      actionOpenAudio();
    }
    if (ImGui::MenuItem("Load 110 Hz Synth Bass Test Tone")) {
      actionLoadBuiltinTestTone(110.0f);
    }
    ImGui::Separator();
#ifdef IOTA_ENABLE_VIDEO_EXPORT
    if (ImGui::MenuItem("Export Video (MP4)...")) {
      openExportModal_ = true;
    }
#else
    ImGui::BeginDisabled();
    ImGui::MenuItem("Export Video (MP4)...");
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("Offline MP4 export is available in the desktop app. Download your .iota project to render on desktop.");
    }
#endif
#ifndef __EMSCRIPTEN__
    ImGui::Separator();
    if (ImGui::MenuItem("Exit")) {
      runOrConfirmUnsaved("Exit Iota Studio", [this]() {
        document_.setDirty(false);
        if (window_) glfwSetWindowShouldClose(window_, GLFW_TRUE);
      });
    }
#endif
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Edit")) {
    const std::string undoLabel = undoStack_.canUndo()
                                      ? ("Undo " + undoStack_.undoDescription() + "\tCtrl+Z")
                                      : "Undo\tCtrl+Z";
    const std::string redoLabel = undoStack_.canRedo()
                                      ? ("Redo " + undoStack_.redoDescription() + "\tCtrl+Y")
                                      : "Redo\tCtrl+Y";
    if (ImGui::MenuItem(undoLabel.c_str(), nullptr, false, undoStack_.canUndo())) {
      actionUndo();
    }
    if (ImGui::MenuItem(redoLabel.c_str(), nullptr, false, undoStack_.canRedo())) {
      actionRedo();
    }
    ImGui::Separator();
    const bool hasElemSel = !hierarchyState_.selectedElements.empty();
    const bool hasCompSel =
        (selectedCompIdx_ >= 0 && selectedCompIdx_ < static_cast<int>(project_.compositions.size()));
    const bool tlKeyCtx = timelineState_.windowFocused && !timelineState_.selectedKeys.empty();
    const bool tlPasteCtx = timelineState_.windowFocused && clipboard_.hasKeyframes();
    const bool canDeleteSel = tlKeyCtx || hasElemSel || selectedCompIdx_ > 0;
    const bool canPrecomp = hierarchyState_.allSelectedInSameComp();
    if (ImGui::MenuItem("Cut\tCtrl+X", nullptr, false, tlKeyCtx || hasElemSel)) {
      if (tlKeyCtx) {
        actionCopyTimelineKeyframes();
        actionDeleteTimelineKeyframes();
      } else {
        actionCutSelection();
      }
    }
    if (ImGui::MenuItem("Copy\tCtrl+C", nullptr, false, tlKeyCtx || hasElemSel || hasCompSel)) {
      if (tlKeyCtx) {
        actionCopyTimelineKeyframes();
      } else {
        actionCopySelection();
      }
    }
    if (ImGui::MenuItem("Paste\tCtrl+V", nullptr, false, tlPasteCtx || hasHierarchyClipboard(true))) {
      if (tlPasteCtx) {
        actionPasteTimelineKeyframes();
      } else {
        actionPasteClipboard();
      }
    }
    if (ImGui::MenuItem("Duplicate\tCtrl+D", nullptr, false, hasElemSel || hasCompSel)) {
      actionDuplicateSelection();
    }
    if (ImGui::MenuItem("Delete\tDel", nullptr, false, canDeleteSel)) {
      if (tlKeyCtx) {
        actionDeleteTimelineKeyframes();
      } else {
        actionDeleteSelection();
      }
    }
    if (ImGui::MenuItem("Split Layer at Playhead\tCtrl+Shift+D", nullptr, false, hasElemSel)) {
      actionSplitSelectedLayers();
    }
    if (ImGui::MenuItem("Pre-Compose Selected\tCtrl+Shift+C", nullptr, false, canPrecomp)) {
      actionPrecomposeSelection();
    }
    ImGui::Separator();
    ImGui::MenuItem("Show Advanced Hidden Properties", nullptr, &showHiddenProps_);
    ImGui::MenuItem("Show Raw Property Keys", nullptr, &showRawPropertyKeys_);
    ImGui::MenuItem("Precise Numeric Inputs", nullptr, &preciseNumericInputs_);
#ifndef __EMSCRIPTEN__
    ImGui::Separator();
    if (ImGui::BeginMenu("Discord Rich Presence")) {
      const bool sdkAvailable = discordPresence_.isSdkAvailable();
      bool rpcEnabled = projectLibrary_.discordRichPresenceEnabled();
      if (!sdkAvailable) {
        ImGui::BeginDisabled();
      }
      if (ImGui::MenuItem("Enable Discord Rich Presence", nullptr, &rpcEnabled)) {
        projectLibrary_.setDiscordRichPresenceEnabled(rpcEnabled);
        discordPresence_.setEnabled(rpcEnabled);
        persistDiscordSettings();
      }
      if (!sdkAvailable) {
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
          ImGui::SetTooltip("Discord Social SDK runtime library is missing in this build.");
        }
      }

      const bool canExpand = sdkAvailable && rpcEnabled;
      bool expanded = projectLibrary_.discordExpandedPresence();
      if (!canExpand) {
        ImGui::BeginDisabled();
      }
      if (ImGui::MenuItem("Expanded Presence", nullptr, &expanded)) {
        projectLibrary_.setDiscordExpandedPresence(expanded);
        discordPresence_.setExpanded(expanded);
        persistDiscordSettings();
      }
      if (!canExpand) {
        ImGui::EndDisabled();
      }
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip(
            "Shows active composition name and export progress.\n"
            "Never shares file paths or private project metadata.");
      }

      ImGui::Separator();
      ImGui::TextDisabled("Status: %s", discordPresence_.statusText().c_str());
      if (rpcEnabled && sdkAvailable) {
        const auto desired = discordPresence_.currentDesiredPayload();
        ImGui::TextDisabled("%s", desired.details.c_str());
        if (desired.state.has_value()) {
          ImGui::TextDisabled("%s", desired.state->c_str());
        }
      }
      ImGui::EndMenu();
    }
#endif
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Viewport")) {
    auto applyPreviewRes = [&](int w, int h, const char* label) {
      previewWidth_ = w;
      previewHeight_ = h;
      project_.metadata.previewWidth = w;
      project_.metadata.previewHeight = h;
      pushUndoState(std::string("Set Resolution: ") + label);
    };
    const int curMetaW = project_.metadata.previewWidth > 0 ? project_.metadata.previewWidth : previewWidth_;
    const int curMetaH = project_.metadata.previewHeight > 0 ? project_.metadata.previewHeight : previewHeight_;
    if (ImGui::MenuItem("HD 720p (1280x720)", nullptr, curMetaW == 1280 && curMetaH == 720)) {
      applyPreviewRes(1280, 720, "1280x720");
    }
    if (ImGui::MenuItem("Full HD 1080p (1920x1080)", nullptr, curMetaW == 1920 && curMetaH == 1080)) {
      applyPreviewRes(1920, 1080, "1920x1080");
    }
    if (ImGui::MenuItem("Vertical 9:16 (1080x1920)", nullptr, curMetaW == 1080 && curMetaH == 1920)) {
      applyPreviewRes(1080, 1920, "1080x1920");
    }
    if (ImGui::MenuItem("Square 1:1 (1080x1080)", nullptr, curMetaW == 1080 && curMetaH == 1080)) {
      applyPreviewRes(1080, 1080, "1080x1080");
    }
    if (ImGui::BeginMenu("Preview Resolution Scale")) {
      if (ImGui::MenuItem("100% (Native)", nullptr, previewScaleMode_ == PreviewScaleMode::Full100)) {
        previewScaleMode_ = PreviewScaleMode::Full100;
      }
      if (ImGui::MenuItem("75%", nullptr, previewScaleMode_ == PreviewScaleMode::Scale75)) {
        previewScaleMode_ = PreviewScaleMode::Scale75;
      }
      if (ImGui::MenuItem("50%", nullptr, previewScaleMode_ == PreviewScaleMode::Scale50)) {
        previewScaleMode_ = PreviewScaleMode::Scale50;
      }
      if (ImGui::MenuItem("Auto Fit Viewport Panel", nullptr, previewScaleMode_ == PreviewScaleMode::AutoFitViewport)) {
        previewScaleMode_ = PreviewScaleMode::AutoFitViewport;
      }
      ImGui::EndMenu();
    }
#ifndef __EMSCRIPTEN__
    if (ImGui::BeginMenu("VSync")) {
      if (ImGui::MenuItem("On (VSync)", nullptr, vsyncMode_ == VSyncMode::On)) {
        vsyncMode_ = VSyncMode::On;
        applySwapIntervalForCurrentMode();
      }
      if (ImGui::MenuItem("Adaptive (-1)", nullptr, vsyncMode_ == VSyncMode::Adaptive)) {
        if (isWaylandPlatform_ || supportsAdaptiveSwapInterval()) {
          vsyncMode_ = VSyncMode::Adaptive;
          applySwapIntervalForCurrentMode();
        } else {
          vsyncMode_ = VSyncMode::On;
          applySwapIntervalForCurrentMode();
          statusBanner_ = "Adaptive VSync not supported by display driver — using standard VSync";
        }
      }
      if (ImGui::MenuItem("Off (Uncapped)", nullptr, vsyncMode_ == VSyncMode::Off)) {
        vsyncMode_ = VSyncMode::Off;
        applySwapIntervalForCurrentMode();
      }
      ImGui::EndMenu();
    }
#endif
    ImGui::Separator();
    ImGui::MenuItem("FXAA Anti-Aliasing", nullptr, &fxaaEnabled_);
    if (ImGui::BeginMenu("Performance Overlay")) {
      if (ImGui::MenuItem("Off", "F3", perfOverlay_.mode == PerfOverlayMode::Off)) {
        perfOverlay_.mode = PerfOverlayMode::Off;
      }
      if (ImGui::MenuItem("Compact HUD", "F3", perfOverlay_.mode == PerfOverlayMode::Compact)) {
        perfOverlay_.mode = PerfOverlayMode::Compact;
      }
      if (ImGui::MenuItem("Detailed Stats + Graph", "F3", perfOverlay_.mode == PerfOverlayMode::Detailed)) {
        perfOverlay_.mode = PerfOverlayMode::Detailed;
      }
      ImGui::Separator();
      if (ImGui::BeginMenu("Corner Anchor")) {
        if (ImGui::MenuItem("Top-Left", nullptr, perfOverlay_.corner == PerfOverlayCorner::TopLeft)) {
          perfOverlay_.corner = PerfOverlayCorner::TopLeft;
        }
        if (ImGui::MenuItem("Top-Right", nullptr, perfOverlay_.corner == PerfOverlayCorner::TopRight)) {
          perfOverlay_.corner = PerfOverlayCorner::TopRight;
        }
        if (ImGui::MenuItem("Bottom-Left", nullptr, perfOverlay_.corner == PerfOverlayCorner::BottomLeft)) {
          perfOverlay_.corner = PerfOverlayCorner::BottomLeft;
        }
        if (ImGui::MenuItem("Bottom-Right", nullptr, perfOverlay_.corner == PerfOverlayCorner::BottomRight)) {
          perfOverlay_.corner = PerfOverlayCorner::BottomRight;
        }
        ImGui::EndMenu();
      }
      ImGui::MenuItem("Show Frame Graph", nullptr, &perfOverlay_.showFrameGraph);
      ImGui::EndMenu();
    }
    if (!project_.compositions.empty()) {
      auto ensureComp0HdrProps = [&]() {
        const auto defComp = iota::model::createDefaultComposition(0);
        auto& comp0 = project_.compositions[0];
        for (const auto& defItem : defComp.props.items()) {
          if (defItem.entry.groupTag == "3_hdrPost" && !comp0.props.contains(defItem.key)) {
            comp0.props.items().push_back(defItem);
          }
        }
      };
      auto& comp0Props = project_.compositions[0].props;
      ImGui::Separator();
      bool hdrOn = comp0Props.getBool("hdrPipeline", true);
      if (ImGui::MenuItem("HDR 16-bit Float Pipeline", nullptr, &hdrOn)) {
        ensureComp0HdrProps();
        comp0Props.setBool("hdrPipeline", hdrOn, "3_hdrPost", "b");
        pushUndoState(hdrOn ? "Enable HDR Pipeline" : "Disable HDR Pipeline");
      }
      bool bloomOn = comp0Props.getBool("bloomEnabled", false);
      if (ImGui::MenuItem("HDR Bloom Glow", nullptr, &bloomOn)) {
        ensureComp0HdrProps();
        comp0Props.setBool("bloomEnabled", bloomOn, "3_hdrPost", "b");
        pushUndoState(bloomOn ? "Enable HDR Bloom" : "Disable HDR Bloom");
      }
      if (ImGui::BeginMenu("Tonemapping")) {
        const std::string curTm = comp0Props.getString("tonemapMode", "None");
        for (const char* tm : {"None", "ACES", "AgX", "PBRNeutral", "Reinhard"}) {
          const bool selected = (curTm == tm);
          if (ImGui::MenuItem(tm, nullptr, selected)) {
            ensureComp0HdrProps();
            comp0Props.setString("tonemapMode", tm, "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
            pushUndoState(std::string("Set Tonemap: ") + tm);
          }
        }
        ImGui::EndMenu();
      }
      if (ImGui::MenuItem("Edit HDR & Bloom Settings...")) {
        ensureComp0HdrProps();
        setSingleSelection(0, -1);
      }
    }
    ImGui::Separator();
    ImGui::MenuItem("Project Panel", nullptr, &showAssetBrowserPanel_);
    ImGui::MenuItem("Sound Keys Panel", nullptr, &showSoundKeysPanel_);
    ImGui::MenuItem("Shader Editor", nullptr, &showShaderEditorPanel_);
    ImGui::MenuItem("Script Editor", nullptr, &showScriptEditorPanel_);
    ImGui::MenuItem("Documentation Panel\tF1", nullptr, &showDocsPanel_);
    ImGui::Separator();
    if (ImGui::MenuItem("Reset Dock Layout")) {
      requestResetDockLayout_ = true;
    }
    ImGui::EndMenu();
  }

  if (ImGui::BeginMenu("Scripts")) {
    const bool hasScriptsDir = !projectLibrary_.scriptsDirectory().empty();
    if (!hasScriptsDir) {
      if (ImGui::MenuItem("Set Up Scripts Folder...")) {
        pendingOpenScriptEditorAfterSetup_ = false;
        showScriptsFolderSetupModal_ = true;
      }
      if (ImGui::MenuItem("Open Script Editor...")) {
        pendingOpenScriptEditorAfterSetup_ = true;
        showScriptsFolderSetupModal_ = true;
      }
    } else {
      const std::string& scriptsDirStr = projectLibrary_.scriptsDirectory();
      if (!scriptsMenuOpenPrev_ || cachedScriptsMenuDir_ != scriptsDirStr) {
        cachedScriptsMenuDir_ = scriptsDirStr;
        cachedScriptsMenuFiles_.clear();
        const auto dir = iota::core::pathFromUtf8(scriptsDirStr);
        std::error_code ec;
        if (std::filesystem::exists(dir, ec)) {
          for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec)) {
              std::string ext = iota::core::pathToUtf8(entry.path().extension());
              for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
              if (ext == ".lua") cachedScriptsMenuFiles_.push_back(entry.path());
            }
          }
          std::sort(cachedScriptsMenuFiles_.begin(), cachedScriptsMenuFiles_.end(),
                    [](const auto& a, const auto& b) {
                      return iota::core::pathToUtf8(a.filename()) < iota::core::pathToUtf8(b.filename());
                    });
        }
      }
      scriptsMenuOpenPrev_ = true;

      const auto dir = iota::core::pathFromUtf8(scriptsDirStr);
      if (cachedScriptsMenuFiles_.empty()) {
        ImGui::TextDisabled("No .lua scripts in folder");
      } else {
        for (const auto& f : cachedScriptsMenuFiles_) {
          const std::string fname = iota::core::pathToUtf8(f.filename());
          if (ImGui::MenuItem(fname.c_str())) {
            std::ifstream in(f, std::ios::binary | std::ios::ate);
            if (in.is_open()) {
              const auto sz = in.tellg();
              std::string code(sz > 0 ? static_cast<size_t>(sz) : 0, '\0');
              in.seekg(0, std::ios::beg);
              if (sz > 0) in.read(code.data(), sz);
              runLuaScriptAndApply(code, fname);
            }
          }
        }
      }

      ImGui::Separator();
      if (ImGui::MenuItem("Open Script Editor...")) {
        showScriptEditorPanel_ = true;
      }
      if (ImGui::MenuItem("Install Starter Scripts")) {
        const int n = iota::script::installStarterScripts(dir, false);
        scriptEditor_.refreshFileList();
        statusBanner_ = n > 0
            ? ("Installed " + std::to_string(n) + " starter script(s) to " + iota::core::pathToUtf8(dir))
            : "All starter scripts already exist in scripts folder.";
      }
      if (ImGui::MenuItem("Reset Starter Scripts")) {
        const int n = iota::script::installStarterScripts(dir, true);
        scriptEditor_.refreshFileList();
        statusBanner_ = "Reset " + std::to_string(n) + " starter script(s) in " + iota::core::pathToUtf8(dir);
      }
      if (ImGui::MenuItem("Change Scripts Folder...")) {
        openScriptsFolderPickerAndSave(false);
      }
    }
    ImGui::EndMenu();
  } else {
    scriptsMenuOpenPrev_ = false;
  }

  if (ImGui::BeginMenu("Help")) {
    if (ImGui::MenuItem("Welcome to Iota Studio...")) {
      showWelcomePanel_ = true;
      welcomePanelState_.focusRequested = true;
    }
    if (ImGui::MenuItem("Documentation...\tF1")) {
      showDocsPanel_ = true;
      docsPanelState_.focusRequested = true;
    }
#ifndef __EMSCRIPTEN__
    ImGui::Separator();
    if (ImGui::MenuItem("Check for Updates...")) {
      updateChecker_.startCheckAsync(IOTA_STUDIO_VERSION,
                                     iota::core::UpdateChecker::kDefaultRepoOwner,
                                     iota::core::UpdateChecker::kDefaultRepoName,
                                     true,
                                     kPreferMcpReleaseAsset);
      openUpdateModal_ = true;
    }
    if (ImGui::MenuItem("Open Releases Page")) {
      openExternalUrl(iota::core::UpdateChecker::kReleasesPageUrl);
    }
#endif
    ImGui::Separator();
#ifdef __EMSCRIPTEN__
    const std::string verLabel = std::string("Iota Studio v") + IOTA_STUDIO_VERSION + " (WebGL2)";
#else
    const std::string verLabel = std::string("Iota Studio v") + IOTA_STUDIO_VERSION;
#endif
    ImGui::MenuItem(verLabel.c_str(), nullptr, false, false);
    ImGui::EndMenu();
  }

#ifdef IOTA_ENABLE_MCP
  if (ImGui::BeginMenu("MCP")) {
    bool liveOn = mcpBridgeHost_.isListening();
    if (ImGui::MenuItem("Enable Live Studio Bridge", nullptr, &liveOn)) {
      if (liveOn) {
        enableMcpLiveBridge();
      } else {
        disableMcpLiveBridge("MCP Live Bridge disabled");
      }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
      ImGui::SetTooltip(
          "Allows local AI agents (via iota_mcp --attach or studio_connect) to inspect and edit this session.\n"
          "Automatically saves a <name>.mcp.iota working copy first so original files are never modified.");
    }
    ImGui::Separator();
    const char* bridgeState =
        !mcpBridgeHost_.isListening()
            ? "Status: Disabled"
            : (mcpBridgeHost_.hasConnectedClient() ? "Status: Listening (Agent Connected)"
                                                   : "Status: Listening (Waiting for Agent)");
    ImGui::MenuItem(bridgeState, nullptr, false, false);
    const std::string reqStr = "Requests Handled: " + std::to_string(mcpBridgeHost_.requestsHandled());
    ImGui::MenuItem(reqStr.c_str(), nullptr, false, false);
    if (!document_.currentPath().empty()) {
      const std::string activeStr = "Active File: " + iota::core::pathFilenameUtf8(document_.currentPath());
      ImGui::MenuItem(activeStr.c_str(), nullptr, false, false);
    }
    if (!mcpOriginalProjectPath_.empty()) {
      const std::string origStr = "Protected Original: " + iota::core::pathFilenameUtf8(mcpOriginalProjectPath_);
      ImGui::MenuItem(origStr.c_str(), nullptr, false, false);
    }
    const std::string curPipe = mcpBridgeHost_.isListening()
                                    ? mcpBridgeHost_.pipeName()
                                    : iota::mcp::defaultLiveBridgePipeName();
#ifdef _WIN32
    if (ImGui::MenuItem("Copy Bridge Pipe Name")) {
      ImGui::SetClipboardText(curPipe.c_str());
      statusBanner_ = "Copied MCP pipe name";
    }
#else
    if (ImGui::MenuItem("Copy Bridge Socket Path")) {
      ImGui::SetClipboardText(curPipe.c_str());
      statusBanner_ = "Copied MCP socket path";
    }
#endif
    ImGui::EndMenu();
  }

  if (mcpBridgeHost_.isListening()) {
    ImGui::Separator();
    const bool clientOn = mcpBridgeHost_.hasConnectedClient();
    ImGui::PushStyleColor(ImGuiCol_Button,
                          clientOn ? ImVec4(0.14f, 0.50f, 0.56f, 1.0f) : ImVec4(0.18f, 0.34f, 0.44f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          clientOn ? ImVec4(0.18f, 0.62f, 0.68f, 1.0f) : ImVec4(0.24f, 0.45f, 0.58f, 1.0f));
    const char* badge = clientOn ? "MCP Live (Connected)" : "MCP Live";
    if (ImGui::SmallButton(badge)) {
      disableMcpLiveBridge("MCP Live Bridge disabled");
    }
    ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
#ifdef _WIN32
      ImGui::SetTooltip("Pipe: %s\nClick to turn off MCP Live Studio Bridge.",
                        mcpBridgeHost_.pipeName().c_str());
#else
      ImGui::SetTooltip("Socket: %s\nClick to turn off MCP Live Studio Bridge.",
                        mcpBridgeHost_.pipeName().c_str());
#endif
    }
  }
#endif

  const auto updSnap = updateChecker_.snapshot();
  if (updSnap.status == iota::core::UpdateCheckStatus::UpdateAvailable) {
    if (!updateBannerNotified_) {
      updateBannerNotified_ = true;
      statusBanner_ = "Update available: " + updSnap.latestRelease.tagName;
    }
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.28f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.65f, 0.36f, 1.0f));
    const std::string badgeLabel = "Update Available (" + updSnap.latestRelease.tagName + ")";
    if (ImGui::SmallButton(badgeLabel.c_str())) {
      openUpdateModal_ = true;
    }
    ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
      ImGui::SetTooltip("Click to view release notes and open the GitHub release link.");
    }
  }

  ImGui::Separator();
  const char* pipeLabel = frameStats_.hdrPipelineActive
                              ? (frameStats_.bloomActive ? "HDR16F+Bloom" : "HDR16F")
                              : (frameStats_.bloomActive ? "SDR8+Bloom" : "SDR8");
  ImGui::TextDisabled("%s | %dx%d | %s | %.1f FPS | Draws: %d | Beat: %.2f",
                      statusBanner_.c_str(),
                      previewWidth_,
                      previewHeight_,
                      pipeLabel,
                      ImGui::GetIO().Framerate,
                      frameStats_.drawCalls,
                      frameStats_.beat);

  ImGui::EndMainMenuBar();
}


void EditorApp::drawAudioTimelinePanel() {
  timelineState_.hasKeyframeClipboard = clipboard_.hasKeyframes();
  TimelineActions tlActions;
  renderTimelinePanel(project_,
                      audio_,
                      frameStats_,
                      visOffsetMs_,
                      hierarchyState_,
                      timelineState_,
                      tlActions,
                      hasHierarchyClipboard(),
                      currentTargetFps(),
                      separatedVec2Props_);

  if (tlActions.requestOpenAudio) {
    actionOpenAudio();
  }
  if (tlActions.requestPlayPause) {
    if (audio_.isPlaying()) {
      audio_.pause();
    } else {
      audio_.play();
    }
  }
  if (tlActions.requestStop) {
    audio_.stop();
    transport_.resetPlayAccum(0.0);
    renderer_.resetSimulation();
  }
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  if (tlActions.requestExport) {
    openExportModal_ = true;
  }
#endif
  if (tlActions.requestSeek) {
    const double prevSec = audio_.currentTimeSeconds();
    audio_.seekSeconds(tlActions.seekTargetSec);
    transport_.resetPlayAccum(tlActions.seekTargetSec);
    if (tlActions.seekCommitResetSim || std::abs(tlActions.seekTargetSec - prevSec) > 0.08) {
      renderer_.resetSimulation();
    }
  }
  if (tlActions.selectionChanged) {
    syncSelectionFromHierarchy();
  }
  if (tlActions.undoSnapshotNeeded) {
    pushUndoState(tlActions.editLabel.empty() ? "Timeline Edit" : tlActions.editLabel);
  }
  if (!tlActions.statusMessage.empty()) {
    statusBanner_ = tlActions.statusMessage;
  }

  if (tlActions.requestCopy) actionCopySelection();
  if (tlActions.requestCut) actionCutSelection();
  if (tlActions.requestPaste) actionPasteClipboard();
  if (tlActions.requestDuplicate) actionDuplicateSelection();
  if (tlActions.requestDelete) actionDeleteSelection();
  if (tlActions.requestPrecompose) actionPrecomposeSelection();
  if (tlActions.requestSplitLayer) actionSplitSelectedLayers();
  if (tlActions.requestCopyKeyframes) actionCopyTimelineKeyframes();
  if (tlActions.requestPasteKeyframes) actionPasteTimelineKeyframes();
  if (tlActions.requestDeleteKeyframes) actionDeleteTimelineKeyframes();
}

void EditorApp::drawSoundKeysPanel() {
  InspectorActions skActions;
  renderSoundKeysPanel(project_,
                       frameStats_,
                       activeSoundKeysRange_,
                       showSoundKeysPanel_,
                       selectedCompIdx_,
                       selectedElemIdx_,
                       skActions);
  if (skActions.requestOpenSoundKeysDocs) {
    openDocsForElement(iota::model::ElementType::SoundKeys);
  }
  if (skActions.undoSnapshotNeeded) {
    pushUndoState(skActions.editLabel.empty() ? "Modify Sound Keys" : skActions.editLabel);
  }
}

#ifdef IOTA_ENABLE_VIDEO_EXPORT
void EditorApp::drawExportModal() {
  if (openExportModal_) {
    ImGui::OpenPopup("Export Video (MP4)");
    openExportModal_ = false;
    exportModalError_.clear();
    exportModalSuccess_.clear();
    {
      const std::string sStr = iota::export_video::formatExportTimecode(exportCfg_.startSec);
      const std::string eStr = iota::export_video::formatExportTimecode(exportCfg_.endSec);
      std::snprintf(exportStartTcBuf_, sizeof(exportStartTcBuf_), "%s", sStr.c_str());
      std::snprintf(exportEndTcBuf_, sizeof(exportEndTcBuf_), "%s", eStr.c_str());
    }
    if (!encoderProbe_.snapshot().probed && !encoderProbe_.isProbing()) {
      encoderProbe_.startAsync();
    }
  }

  if (openExportModal_ || ImGui::IsPopupOpen("Export Video (MP4)")) {
    ImGui::SetNextWindowSizeConstraints(ImVec2(500.0f, 0.0f), ImVec2(660.0f, 820.0f));
  }
  if (ImGui::BeginPopupModal("Export Video (MP4)", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    const bool exporting = exportSession_.isActive();
    const auto hwCaps = encoderProbe_.snapshot();
    const bool probingHw = encoderProbe_.isProbing();

    auto showWrappedTooltip = [](const char* text) {
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(360.0f);
        ImGui::TextWrapped("%s", text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
      }
    };

    ImGui::BeginDisabled(exporting);

    // --- Selectable Output Composition ---
    if (!project_.compositions.empty()) {
      ImGui::SeparatorText("Output Composition");
      int expCompIdx = !exportCfg_.targetCompositionId.empty()
                           ? iota::model::findCompositionIndexById(project_, exportCfg_.targetCompositionId)
                           : iota::model::resolveMainCompositionIndex(project_);
      if (expCompIdx < 0 || expCompIdx >= static_cast<int>(project_.compositions.size())) {
        expCompIdx = iota::model::resolveMainCompositionIndex(project_);
        exportCfg_.targetCompositionId = project_.compositions[static_cast<size_t>(expCompIdx)].id;
      }
      const auto& selExpComp = project_.compositions[static_cast<size_t>(expCompIdx)];
      const bool selIsMain = (selExpComp.id == project_.metadata.mainCompositionId);
      const std::string expCompLbl =
          "[" + std::to_string(expCompIdx) + "] " + selExpComp.displayName + (selIsMain ? " [Main]" : "");
      ImGui::SetNextItemWidth(320.0f);
      if (ImGui::BeginCombo("Composition", expCompLbl.c_str())) {
        for (int ci = 0; ci < static_cast<int>(project_.compositions.size()); ++ci) {
          const auto& c = project_.compositions[static_cast<size_t>(ci)];
          const bool isM = (c.id == project_.metadata.mainCompositionId);
          const std::string lbl = "[" + std::to_string(ci) + "] " + c.displayName + (isM ? " [Main]" : "");
          if (ImGui::Selectable(lbl.c_str(), ci == expCompIdx)) {
            exportCfg_.targetCompositionId = c.id;
            exportCfg_.width = iota::model::effectiveCompositionWidth(project_, ci);
            exportCfg_.height = iota::model::effectiveCompositionHeight(project_, ci);
            exportCfg_.fps = iota::model::effectiveCompositionFps(project_, ci);
          }
        }
        ImGui::EndCombo();
      }
      showWrappedTooltip("Choose any composition in the project as the render target. Selecting a composition loads its dimensions and frame rate.");
    }

    ImGui::SeparatorText("Resolution & Frame Rate");
    if (ImGui::Button("720p60")) {
      exportCfg_.width = 1280; exportCfg_.height = 720; exportCfg_.fps = 60; exportCfg_.videoBitrateKbps = 12000;
    }
    ImGui::SameLine();
    if (ImGui::Button("1080p60")) {
      exportCfg_.width = 1920; exportCfg_.height = 1080; exportCfg_.fps = 60; exportCfg_.videoBitrateKbps = 18000;
    }
    ImGui::SameLine();
    if (ImGui::Button("1440p60")) {
      exportCfg_.width = 2560; exportCfg_.height = 1440; exportCfg_.fps = 60; exportCfg_.videoBitrateKbps = 28000;
    }
    ImGui::SameLine();
    if (ImGui::Button("Shorts 1080x1920")) {
      exportCfg_.width = 1080; exportCfg_.height = 1920; exportCfg_.fps = 60; exportCfg_.videoBitrateKbps = 16000;
    }

    ImGui::PushItemWidth(260.0f);
    if (ImGui::InputInt("Width", &exportCfg_.width)) {
      exportCfg_.width = std::clamp((exportCfg_.width + 1) & ~1, 64, 7680);
    }
    if (ImGui::InputInt("Height", &exportCfg_.height)) {
      exportCfg_.height = std::clamp((exportCfg_.height + 1) & ~1, 64, 7680);
    }
    exportCfg_.width = std::clamp((exportCfg_.width + 1) & ~1, 64, 7680);
    exportCfg_.height = std::clamp((exportCfg_.height + 1) & ~1, 64, 7680);
    if (ImGui::InputInt("Frame Rate (FPS)", &exportCfg_.fps)) {
      exportCfg_.fps = std::clamp(exportCfg_.fps, 1, 120);
    }

    ImGui::SeparatorText("Hardware & Video Encoder");

    static constexpr iota::export_video::VideoCodec kCodecs[] = {
        iota::export_video::VideoCodec::H264,
        iota::export_video::VideoCodec::H265,
        iota::export_video::VideoCodec::AV1,
    };
    if (ImGui::BeginCombo("Video Codec", iota::export_video::videoCodecDisplayName(exportCfg_.codec))) {
      for (auto codec : kCodecs) {
        const bool sel = (exportCfg_.codec == codec);
        if (ImGui::Selectable(iota::export_video::videoCodecDisplayName(codec), sel)) {
          exportCfg_.codec = codec;
        }
        if (sel) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    showWrappedTooltip(
        "H.264 / AVC offers maximum compatibility with Discord, YouTube, and mobile players.\n"
        "H.265 / HEVC produces smaller files at the same bitrate.\n"
        "AV1 delivers the highest compression efficiency (supports NVENC, VA-API, AMF, QSV, and CPU SVT-AV1).");

    auto backendOptionLabel = [&](iota::export_video::VideoEncoderBackend b) -> std::string {
      std::string lbl = iota::export_video::videoEncoderBackendDisplayName(b);
      if (probingHw && !hwCaps.probed) {
        lbl += "  [Detecting...]";
      } else if (hwCaps.probed) {
        if (!hwCaps.ffmpegAvailable) {
          lbl += "  [FFmpeg Missing]";
        } else if (b == iota::export_video::VideoEncoderBackend::Auto) {
          lbl += hwCaps.hasAnyHardware() ? "  [GPU Ready]" : "  [CPU Mode]";
        } else if (hwCaps.supports(b, exportCfg_.codec)) {
          lbl += "  [Available]";
        } else {
          lbl += "  [Not Detected]";
        }
      }
      return lbl;
    };

    static constexpr iota::export_video::VideoEncoderBackend kBackends[] = {
        iota::export_video::VideoEncoderBackend::Auto,
        iota::export_video::VideoEncoderBackend::NvidiaNvenc,
#ifndef _WIN32
        iota::export_video::VideoEncoderBackend::LinuxVaApi,
#endif
        iota::export_video::VideoEncoderBackend::AmdAmf,
        iota::export_video::VideoEncoderBackend::IntelQsv,
        iota::export_video::VideoEncoderBackend::CpuSoftware,
    };
    const std::string curBackendLabel = backendOptionLabel(exportCfg_.encoderBackend);
    if (ImGui::BeginCombo("Hardware / Encoder", curBackendLabel.c_str())) {
      for (auto b : kBackends) {
        const bool sel = (exportCfg_.encoderBackend == b);
        const std::string optLabel = backendOptionLabel(b);
        if (ImGui::Selectable(optLabel.c_str(), sel)) {
          exportCfg_.encoderBackend = b;
        }
        if (sel) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    showWrappedTooltip(
        "Auto uses GPU hardware acceleration (NVIDIA NVENC, Linux VA-API, AMD AMF, or Intel Quick Sync) when detected, "
        "which significantly speeds up MP4 rendering and reduces CPU usage.\n"
        "Select CPU Software (x264 / x265) for maximum software encoding quality.");

    static constexpr iota::export_video::EncoderPreset kPresets[] = {
        iota::export_video::EncoderPreset::Fast,
        iota::export_video::EncoderPreset::Balanced,
        iota::export_video::EncoderPreset::Quality,
    };
    if (ImGui::BeginCombo("Quality / Speed Preset",
                          iota::export_video::encoderPresetDisplayName(exportCfg_.encoderPreset))) {
      for (auto preset : kPresets) {
        const bool sel = (exportCfg_.encoderPreset == preset);
        if (ImGui::Selectable(iota::export_video::encoderPresetDisplayName(preset), sel)) {
          exportCfg_.encoderPreset = preset;
        }
        if (sel) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    showWrappedTooltip(
        "Controls the trade-off between export speed and compression efficiency for both GPU and CPU encoders.");

    if (ImGui::InputInt("Video Bitrate (kbps)", &exportCfg_.videoBitrateKbps)) {
      exportCfg_.videoBitrateKbps = std::clamp(exportCfg_.videoBitrateKbps, 500, 100000);
    }

    ImGui::Checkbox("Auto-fallback to CPU if hardware encoder fails", &exportCfg_.fallbackToCpuOnError);
    showWrappedTooltip(
        "When enabled, if a selected GPU encoder is unavailable on the current GPU or driver, export "
        "automatically falls back to CPU Software (libx264 / libx265 / libsvtav1) instead of aborting.");
    ImGui::Checkbox("FXAA Anti-Aliasing", &exportCfg_.fxaa);

    if (probingHw) {
      ImGui::TextDisabled("Hardware Status: Detecting GPU hardware encoders...");
    } else if (!hwCaps.ffmpegAvailable) {
      ImGui::TextColored(ImVec4(1.0f, 0.40f, 0.40f, 1.0f),
                         "FFmpeg not found — install FFmpeg to export MP4 videos.");
    } else if (hwCaps.hasAnyHardware()) {
      ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.55f, 1.0f), "%s", hwCaps.summaryText().c_str());
    } else {
      ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f),
                         "No GPU encoder detected — CPU Software encoding will be used.");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(probingHw);
    if (ImGui::SmallButton("Re-detect")) {
      encoderProbe_.startAsync();
    }
    ImGui::EndDisabled();

    ImGui::SeparatorText("Time Range & Output");
    auto syncExportTimecodeBuffers = [&]() {
      const std::string sStr = iota::export_video::formatExportTimecode(exportCfg_.startSec);
      const std::string eStr = iota::export_video::formatExportTimecode(exportCfg_.endSec);
      std::snprintf(exportStartTcBuf_, sizeof(exportStartTcBuf_), "%s", sStr.c_str());
      std::snprintf(exportEndTcBuf_, sizeof(exportEndTcBuf_), "%s", eStr.c_str());
    };
    if (ImGui::Checkbox("Use MM:SS.mmm time format", &exportUseTimecode_)) {
      syncExportTimecodeBuffers();
    }
    showWrappedTooltip(
        "Enter Start / End times as minutes:seconds.milliseconds (e.g. 01:29.500 or 01:29:500) instead of decimal seconds.");
    const bool hasWorkArea =
        (project_.metadata.workAreaStartSec >= 0.0 || project_.metadata.workAreaEndSec >= 0.0);
    ImGui::SameLine();
    ImGui::BeginDisabled(!hasWorkArea);
    if (ImGui::SmallButton("Use Work Area")) {
      exportCfg_.startSec = std::max(0.0, project_.metadata.workAreaStartSec);
      exportCfg_.endSec = (project_.metadata.workAreaEndSec >= 0.0) ? project_.metadata.workAreaEndSec : 0.0;
      syncExportTimecodeBuffers();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("Set export Start/End times from the timeline's active B/N work area.");
    }

    if (exportUseTimecode_) {
      if (ImGui::InputText("Start Time (MM:SS.mmm)", exportStartTcBuf_, sizeof(exportStartTcBuf_),
                           ImGuiInputTextFlags_EnterReturnsTrue)) {
        if (auto parsed = iota::export_video::parseExportTimecode(exportStartTcBuf_)) {
          exportCfg_.startSec = std::max(0.0, *parsed);
        }
        syncExportTimecodeBuffers();
      }
      if (ImGui::IsItemDeactivatedAfterEdit()) {
        if (auto parsed = iota::export_video::parseExportTimecode(exportStartTcBuf_)) {
          exportCfg_.startSec = std::max(0.0, *parsed);
        }
        syncExportTimecodeBuffers();
      }

      if (ImGui::InputText("End Time (MM:SS.mmm, 0 = full)", exportEndTcBuf_, sizeof(exportEndTcBuf_),
                           ImGuiInputTextFlags_EnterReturnsTrue)) {
        if (auto parsed = iota::export_video::parseExportTimecode(exportEndTcBuf_)) {
          exportCfg_.endSec = std::max(0.0, *parsed);
        }
        syncExportTimecodeBuffers();
      }
      if (ImGui::IsItemDeactivatedAfterEdit()) {
        if (auto parsed = iota::export_video::parseExportTimecode(exportEndTcBuf_)) {
          exportCfg_.endSec = std::max(0.0, *parsed);
        }
        syncExportTimecodeBuffers();
      }
      ImGui::SameLine();
      if (ImGui::SmallButton("Full")) {
        exportCfg_.startSec = 0.0;
        exportCfg_.endSec = 0.0;
        syncExportTimecodeBuffers();
      }
    } else {
      if (ImGui::InputDouble("Start Time (sec)", &exportCfg_.startSec, 0.5, 5.0, "%.3f")) {
        exportCfg_.startSec = std::max(0.0, exportCfg_.startSec);
        syncExportTimecodeBuffers();
      }
      if (ImGui::InputDouble("End Time (sec, 0 = full)", &exportCfg_.endSec, 0.5, 5.0, "%.3f")) {
        exportCfg_.endSec = std::max(0.0, exportCfg_.endSec);
        syncExportTimecodeBuffers();
      }
    }
    {
      const double effEnd = (exportCfg_.endSec > exportCfg_.startSec)
                                ? exportCfg_.endSec
                                : std::max(exportCfg_.startSec, audio_.durationSeconds());
      const double effDur = std::max(0.0, effEnd - exportCfg_.startSec);
      ImGui::TextDisabled("Export span: %s -> %s  (Duration: %s)",
                          iota::export_video::formatExportTimecode(exportCfg_.startSec).c_str(),
                          iota::export_video::formatExportTimecode(effEnd).c_str(),
                          iota::export_video::formatExportTimecode(effDur).c_str());
    }

    char outBuf[1024]{};
    const std::string outUtf8 = iota::core::pathToUtf8(exportCfg_.outputPath);
    std::snprintf(outBuf, sizeof(outBuf), "%s", outUtf8.c_str());
    if (ImGui::InputText("Output MP4", outBuf, sizeof(outBuf))) {
      exportCfg_.outputPath = iota::core::pathFromUtf8(outBuf);
    }
    ImGui::PopItemWidth();
    ImGui::SameLine();
    if (ImGui::Button("Browse...") && window_) {
      static constexpr platform::FileDialogFilter kFilters[] = {
          {"MP4 Video (*.mp4)", "mp4"},
      };
      if (auto chosen = platform::showSaveFileDialog(
              window_, "Save Exported Video", kFilters, "mp4", "iota_export.mp4")) {
        exportCfg_.outputPath = *chosen;
      }
    }

    ImGui::EndDisabled();

    ImGui::Separator();
    if (exporting) {
      ImGui::Text("Active Encoder: %s (%s)",
                  exportSession_.activeEncoderDisplayName().c_str(),
                  exportSession_.activeFfmpegEncoder().c_str());
      if (exportSession_.usedCpuFallback()) {
        const std::string notice = exportSession_.fallbackNotice();
        ImGui::PushTextWrapPos(480.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f), "%s", notice.c_str());
        ImGui::PopTextWrapPos();
      }

      const int encoded = exportSession_.encodedFrames();
      const int total = exportSession_.totalFrames();
      const float prog = total > 0 ? static_cast<float>(encoded) / static_cast<float>(total) : 0.0f;
      ImGui::ProgressBar(prog, ImVec2(360.0f, 0.0f));
      ImGui::Text("Encoding frame %d / %d (pre-roll %d / %d)...",
                  encoded,
                  total,
                  exportSession_.currentPreRollIndex(),
                  exportCfg_.preRollFrames);

      const double elapsedSec = std::max(0.0, glfwGetTime() - exportStartWallSec_);
      if (encoded > 0 && elapsedSec > 0.05) {
        const double fpsSpeed = static_cast<double>(encoded) / elapsedSec;
        const double rtMult = fpsSpeed / static_cast<double>(std::max(1, exportCfg_.fps));
        const int etaTotalSec = static_cast<int>(std::llround(
            static_cast<double>(std::max(0, total - encoded)) / std::max(0.05, fpsSpeed)));
        ImGui::TextDisabled("Speed: %.1f fps (%.2fx realtime)  |  ETA %d:%02d",
                            fpsSpeed,
                            rtMult,
                            etaTotalSec / 60,
                            etaTotalSec % 60);
      } else {
        ImGui::TextDisabled("Warming up pre-roll & encoder...");
      }

      if (ImGui::Button("Cancel Export")) {
        exportSession_.cancel();
        statusBanner_ = "Export cancelled";
      }
    } else {
      if (!exportModalError_.empty()) {
        ImGui::PushTextWrapPos(480.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.42f, 1.0f), "%s", exportModalError_.c_str());
        ImGui::PopTextWrapPos();
      } else if (!exportModalSuccess_.empty()) {
        ImGui::PushTextWrapPos(480.0f);
        ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.55f, 1.0f), "%s", exportModalSuccess_.c_str());
        ImGui::PopTextWrapPos();
      }

      if (ImGui::Button("Start Export")) {
        exportCfg_.visOffsetMs = visOffsetMs_;
        exportStartWallSec_ = glfwGetTime();
        exportModalError_.clear();
        exportModalSuccess_.clear();
        std::string err;
        renderer_.resetSimulation();
        if (exportSession_.begin(exportCfg_, audio_, &err, hwCaps.probed ? &hwCaps : nullptr)) {
          std::string msg = "Exporting MP4 (" + exportSession_.activeEncoderDisplayName() + ")";
          if (exportSession_.usedCpuFallback() && !exportSession_.fallbackNotice().empty()) {
            msg += " — " + exportSession_.fallbackNotice();
          }
          statusBanner_ = std::move(msg);
        } else {
          statusBanner_ = "Export failed to start: " + err;
          exportModalError_ = std::move(err);
        }
      }
      ImGui::SameLine();
      if (ImGui::Button("Close")) {
        ImGui::CloseCurrentPopup();
      }
    }

    ImGui::EndPopup();
  }
}
#endif

void EditorApp::drawAssetBrowserPanel() {
  AssetBrowserActions actions;
  renderAssetBrowserPanel(project_,
                          audio_,
                          *device_,
                          renderer_,
                          assetBrowserState_,
                          selectedCompIdx_,
                          selectedElemIdx_,
                          showAssetBrowserPanel_,
                          actions);

  if (actions.selectCompIdx >= 0) {
    setSingleSelection(actions.selectCompIdx, actions.selectElemIdx);
  }
  if (actions.invalidateLocalAssets) {
    renderer_.invalidateLocalAssets();
  }
  if (actions.requestImportImages && window_) {
    static constexpr platform::FileDialogFilter kFilters[] = {
        {"Images (*.png;*.jpg;*.jpeg;*.bmp;*.tga)", "png;jpg;jpeg;bmp;tga"},
        {"All Files (*.*)", "*"},
    };
    platform::requestOpenFiles(window_, "Import Image Assets into Project", kFilters,
        [this](std::vector<std::filesystem::path> chosen) {
          int imported = 0;
          for (const auto& path : chosen) {
            auto bytes = readAllBytes(path);
            if (!bytes.empty()) {
              const std::string fname = iota::core::pathFilenameUtf8(path);
              project_.localAssets[fname] = std::move(bytes);
              assetBrowserState_.selectedKind = BrowserItemKind::LocalImage;
              assetBrowserState_.selectedLabel = fname;
              assetBrowserState_.selectedUri = "local:" + fname;
              ++imported;
            }
          }
          if (imported > 0) {
            renderer_.invalidateLocalAssets();
            pushUndoState(imported == 1 ? "Import Image Asset" : "Import Image Assets");
            statusBanner_ = "Imported " + std::to_string(imported) + " asset(s)";
          }
        });
  }
  if (actions.requestImportVideos && window_) {
    static constexpr platform::FileDialogFilter kFilters[] = {
        {"Videos (*.mp4;*.m4v;*.mov;*.webm;*.mkv;*.avi)", "mp4;m4v;mov;webm;mkv;avi"},
        {"All Files (*.*)", "*"},
    };
    platform::requestOpenFiles(window_, "Import Video Clips into Project (Recommended <= 12 MB)", kFilters,
        [this](std::vector<std::filesystem::path> chosen) {
          int imported = 0;
          for (const auto& path : chosen) {
            auto bytes = readAllBytes(path);
            if (!bytes.empty()) {
              const std::string fname = iota::core::pathFilenameUtf8(path);
              project_.localAssets[fname] = std::move(bytes);
              assetBrowserState_.selectedKind = BrowserItemKind::LocalImage;
              assetBrowserState_.selectedLabel = fname;
              assetBrowserState_.selectedUri = "local:" + fname;
              ++imported;
            }
          }
          if (imported > 0) {
            renderer_.invalidateLocalAssets();
            pushUndoState(imported == 1 ? "Import Video Clip" : "Import Video Clips");
            statusBanner_ = "Imported " + std::to_string(imported) + " video clip(s)";
          }
        });
  }
  if (actions.requestImportShaders && window_) {
    static constexpr platform::FileDialogFilter kFilters[] = {
        {"Shaders (*.glsl;*.frag;*.vert;*.fsh;*.vsh;*.fs;*.vs)", "glsl;frag;vert;fsh;vsh;fs;vs"},
        {"All Files (*.*)", "*"},
    };
    platform::requestOpenFiles(window_, "Import GLSL Shader Assets into Project", kFilters,
        [this](std::vector<std::filesystem::path> chosen) {
          int imported = 0;
          for (const auto& path : chosen) {
            auto bytes = readAllBytes(path);
            if (!bytes.empty()) {
              const std::string fname = iota::core::pathFilenameUtf8(path);
              project_.localAssets[fname] = std::move(bytes);
              assetBrowserState_.selectedKind = BrowserItemKind::LocalImage;
              assetBrowserState_.selectedLabel = fname;
              assetBrowserState_.selectedUri = "local:" + fname;
              ++imported;
            }
          }
          if (imported > 0) {
            renderer_.invalidateLocalAssets();
            pushUndoState(imported == 1 ? "Import Shader Asset" : "Import Shader Assets");
            statusBanner_ = "Imported " + std::to_string(imported) + " shader(s)";
          }
        });
  }
  if (actions.requestReplaceLocalAsset && !actions.replaceTargetName.empty() && window_) {
    static constexpr platform::FileDialogFilter kFilters[] = {
        {"Supported Assets", "png;jpg;jpeg;bmp;tga;glsl;frag;vert;fsh;vsh;fs;vs"},
        {"All Files (*.*)", "*"},
    };
    const std::string targetName = actions.replaceTargetName;
    platform::requestOpenFile(window_, "Replace Local Asset File", kFilters,
        [this, targetName](std::filesystem::path chosen) {
          auto bytes = readAllBytes(chosen);
          if (!bytes.empty()) {
            project_.localAssets[targetName] = std::move(bytes);
            renderer_.invalidateLocalAssets();
            pushUndoState("Replace Local Asset");
            statusBanner_ = "Replaced local:" + targetName;
          }
        });
  }
  if (actions.requestImportAudio) {
    actionOpenAudio();
  }
  if (actions.requestLoadAudioPath && !actions.loadAudioPath.empty()) {
    const std::filesystem::path audioDiskPath = iota::core::pathFromUtf8(actions.loadAudioPath);
    std::string err;
    if (audio_.loadFile(audioDiskPath, &err)) {
      project_.metadata.audioPath = iota::core::pathToUtf8(audioDiskPath);
      transport_.resetPlayAccum(0.0);
      renderer_.resetSimulation();
      audio_.play();
      statusBanner_ = "Playing " + iota::core::pathFilenameUtf8(audioDiskPath);
    } else {
      statusBanner_ = "Audio load failed: " + err;
    }
  }
  if (actions.undoSnapshotNeeded) {
    pushUndoState(actions.editLabel.empty() ? "Modify Assets" : actions.editLabel);
  }
  if (actions.requestEditShader && !actions.editShaderAssetName.empty()) {
    openShaderInEditor(actions.editShaderAssetName);
  }
}

void EditorApp::drawProjectManagerModal() {
  ProjectManagerActions actions;
  CommunityTemplatesView communityView{
      communityTemplates_,
      communityLoading_,
      communityDownloading_,
      communityFromCache_,
      communityStatus_,
      communityError_,
      communityActiveId_,
  };
  renderProjectManagerModal(openProjectManagerModal_,
                            project_,
                            document_.currentPath(),
                            document_.isDirty(),
                            projectLibrary_,
                            bundledTemplates_,
                            communityView,
                            projectManagerState_,
                            actions);

  if (actions.registryModified && !isSmokeTest_) {
    projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
    platform::syncPersistentStorage();
  }
  if (actions.openFileDialog) {
    actionOpenPreset();
  }
  if (actions.openRecentFile && !actions.openPath.empty()) {
    loadProjectFromPath(actions.openPath);
  }
  if (actions.refreshCommunityCatalog) {
    refreshCommunityCatalog();
  }
  if (actions.openSubmitTemplateUrl) {
    platform::openExternalUrl(window_, iota::preset_io::kCommunityTemplatesRepoUrl);
  }
  if (actions.createCommunityTemplate &&
      actions.communityTemplateIndex >= 0 &&
      actions.communityTemplateIndex < static_cast<int>(communityTemplates_.size())) {
    openCommunityTemplate(communityTemplates_[static_cast<size_t>(actions.communityTemplateIndex)],
                          "",
                          "",
                          actions.createAndSaveProject);
  } else if (actions.createBundledTemplate &&
             actions.bundledTemplateIndex >= 0 &&
             actions.bundledTemplateIndex < static_cast<int>(bundledTemplates_.size())) {
    openBundledTemplate(bundledTemplates_[static_cast<size_t>(actions.bundledTemplateIndex)],
                        projectManagerState_.newName,
                        projectManagerState_.newWidth,
                        projectManagerState_.newHeight,
                        projectManagerState_.newFps,
                        projectManagerState_.newNotes,
                        actions.createAndSaveProject);
  } else if (actions.createTemplateProject || actions.createAndSaveProject) {
    auto created = iota::preset_io::createProjectFromTemplate(actions.templateKind,
                                                              projectManagerState_.newName,
                                                              projectManagerState_.newWidth,
                                                              projectManagerState_.newHeight,
                                                              projectManagerState_.newFps);
    created.metadata.notes = projectManagerState_.newNotes;
    if (projectManagerState_.newEnvModeIdx == 1) {
      const int envIdx = iota::model::addComposition(created, "360° Environment");
      auto& envComp = created.compositions[static_cast<size_t>(envIdx)];
      envComp.environmentMode = "Cubemap360";
      envComp.cubemapFaceSize = std::clamp(projectManagerState_.newCubemapSize, 128, 2048);
      if (const auto* preset = iota::engine::findBuiltinShaderPreset("cosmic_environment")) {
        const std::string assetName = iota::engine::instantiateBuiltinShaderAsset(created, *preset);
        auto shEl = iota::model::createDefaultElement(iota::model::ElementType::CustomShader);
        iota::model::assignFreshElementId(created, shEl);
        shEl.displayName = "360° Cosmic Environment";
        shEl.props.setString("blendMode", "Opaque", "_child Opaque Alpha", "0_general");
        shEl.props.setString("TargetImage", "composition:0", "img composition:0", "1_appearance");
        shEl.props.setString("shaderFragment", "local:" + assetName, "etxt", "shader");
        envComp.elements.push_back(std::move(shEl));
      }
    }
    applyCreatedTemplateProject(std::move(created), actions.createAndSaveProject);
  }
  if (actions.applyCurrentSettings) {
    project_.metadata.name = projectManagerState_.curName;
    project_.metadata.notes = projectManagerState_.curNotes;
    project_.metadata.previewWidth = projectManagerState_.curWidth;
    project_.metadata.previewHeight = projectManagerState_.curHeight;
    project_.metadata.targetFps = projectManagerState_.curFps;
    applyProjectMetadata(project_.metadata);
    pushUndoState("Update Project Settings");
    statusBanner_ = "Updated project settings";
  }
  if (actions.requestChangeAudio) {
    actionOpenAudio();
  }
  if (actions.requestCleanUnusedAssets) {
    const int removed = iota::model::removeUnusedLocalAssets(project_);
    if (removed > 0) {
      renderer_.invalidateLocalAssets();
      pushUndoState("Remove Unused Assets");
      statusBanner_ = "Removed " + std::to_string(removed) + " unused asset(s)";
    } else {
      statusBanner_ = "No unused local assets found";
    }
  }
  if (actions.requestSave) saveCurrentProject();
  if (actions.requestSaveAsIota) saveProjectAsDialog("iota");
  if (actions.requestExportViz) saveProjectAsDialog("viz");
  if (actions.requestExportJson) saveProjectAsDialog("json");
}

void EditorApp::drawUpdateModal() {
  const auto snap = updateChecker_.snapshot();
  UpdateModalActions actions;
  renderUpdateModal(openUpdateModal_, snap, actions);

  if (actions.requestRecheck) {
    updateChecker_.startCheckAsync(IOTA_STUDIO_VERSION,
                                   iota::core::UpdateChecker::kDefaultRepoOwner,
                                   iota::core::UpdateChecker::kDefaultRepoName,
                                   true,
                                   kPreferMcpReleaseAsset);
  }
  if (actions.requestOpenUrl && !actions.urlToOpen.empty()) {
    openExternalUrl(actions.urlToOpen);
  }
  if (actions.copiedLink) {
    statusBanner_ = "Copied release link to clipboard";
  }
}

void EditorApp::drawVizImportNoticeModal() {
  if (openVizImportNoticeModal_) {
    ImGui::OpenPopup("Preset compatibility notice");
    openVizImportNoticeModal_ = false;
  }

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(520.0f, 0.0f), ImGuiCond_Appearing);

  if (!ImGui::BeginPopupModal("Preset compatibility notice", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    return;
  }

  if (!lastImportedVizName_.empty()) {
    ImGui::TextDisabled("Imported preset: %s", lastImportedVizName_.c_str());
    ImGui::Spacing();
  }

  ImGui::TextWrapped("When importing an Avee Player preset (.viz), some settings may require manual adjustment.");
  ImGui::Spacing();
  ImGui::TextWrapped(
      "Iota Studio uses a different rendering engine, audio analysis pipeline, and effect implementation. "
      "Consequently, certain visual properties and audio-reactive behaviors may differ from the original preset.");
  ImGui::Spacing();
  ImGui::TextUnformatted("You may need to adjust:");
  ImGui::BulletText("Effect intensity and blending");
  ImGui::BulletText("Audio sensitivity and smoothing");
  ImGui::BulletText("Spectrum and frequency ranges");
  ImGui::BulletText("Particle behavior and animation");
  ImGui::BulletText("Shader parameters and colors");
  ImGui::Spacing();
  ImGui::TextWrapped("Your imported preset will remain editable.");

  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  ImGui::Checkbox("Don't show this notice again", &vizNoticeDontShowAgain_);

  ImGui::Spacing();
  const bool okClicked = ImGui::Button("OK", ImVec2(120.0f, 0.0f));
  ImGui::SetItemDefaultFocus();
  if (okClicked || ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
    if (vizNoticeDontShowAgain_) {
      projectLibrary_.setSuppressVizImportNotice(true);
      projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
      platform::syncPersistentStorage();
    }
    ImGui::CloseCurrentPopup();
  }

  ImGui::EndPopup();
}

void EditorApp::runOrConfirmUnsaved(const std::string& label, std::function<void()> action) {
  if (!document_.isDirty() || isSmokeTest_) {
    if (action) action();
    return;
  }
  pendingUnsavedActionLabel_ = label;
  pendingAfterUnsavedConfirm_ = std::move(action);
  openUnsavedConfirmModal_ = true;
}

void EditorApp::drawUnsavedConfirmModal() {
  if (openUnsavedConfirmModal_) {
    ImGui::OpenPopup("Unsaved Changes");
    openUnsavedConfirmModal_ = false;
  }

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(430.0f, 0.0f), ImGuiCond_Appearing);

  if (!ImGui::BeginPopupModal("Unsaved Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    return;
  }

  ImGui::TextWrapped("The current project \"%s\" has unsaved changes.",
                     project_.metadata.name.empty() ? "Untitled Project" : project_.metadata.name.c_str());
  if (!pendingUnsavedActionLabel_.empty()) {
    ImGui::TextDisabled("Action: %s", pendingUnsavedActionLabel_.c_str());
  }
  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();

  if (ImGui::Button("Save & Continue", ImVec2(140.0f, 0.0f))) {
    saveCurrentProject();
    if (!document_.isDirty()) {
      auto fn = std::move(pendingAfterUnsavedConfirm_);
      pendingAfterUnsavedConfirm_ = nullptr;
      pendingUnsavedActionLabel_.clear();
      ImGui::CloseCurrentPopup();
      if (fn) fn();
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Discard Changes", ImVec2(140.0f, 0.0f))) {
    auto fn = std::move(pendingAfterUnsavedConfirm_);
    pendingAfterUnsavedConfirm_ = nullptr;
    pendingUnsavedActionLabel_.clear();
    document_.setDirty(false);
    ImGui::CloseCurrentPopup();
    if (fn) fn();
  }
  ImGui::SameLine();
  if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    pendingAfterUnsavedConfirm_ = nullptr;
    pendingUnsavedActionLabel_.clear();
    ImGui::CloseCurrentPopup();
  }

  ImGui::EndPopup();
}

void EditorApp::openShaderInEditor(std::string_view assetName) {
  showShaderEditorPanel_ = true;
  shaderEditor_.openAsset(project_, assetName);
}

void EditorApp::drawShaderEditorPanel() {
  ShaderEditorActions actions;
  shaderEditor_.render(project_, showShaderEditorPanel_, frameStats_.lastError, codeFont_, actions);

  if (actions.modified) {
    document_.setDirty(true);
    updateWindowTitle();
  }
  if (actions.undoSnapshotNeeded) {
    pushUndoState(actions.editLabel.empty() ? "Edit Shader" : actions.editLabel);
  }
  if (actions.requestImportShader && window_) {
    static constexpr platform::FileDialogFilter kFilters[] = {
        {"Shaders (*.glsl;*.frag;*.vert;*.fsh;*.vsh;*.fs;*.vs)", "glsl;frag;vert;fsh;vsh;fs;vs"},
        {"All Files (*.*)", "*"},
    };
    platform::requestOpenFiles(window_, "Import GLSL Shader Assets into Project", kFilters,
        [this](std::vector<std::filesystem::path> chosen) {
          std::string firstImported;
          int imported = 0;
          for (const auto& path : chosen) {
            auto bytes = readAllBytes(path);
            if (!bytes.empty()) {
              const std::string fname = iota::core::pathFilenameUtf8(path);
              project_.localAssets[fname] = std::move(bytes);
              if (firstImported.empty()) firstImported = fname;
              ++imported;
            }
          }
          if (imported > 0) {
            renderer_.invalidateLocalAssets();
            pushUndoState(imported == 1 ? "Import Shader Asset" : "Import Shader Assets");
            openShaderInEditor(firstImported);
            statusBanner_ = "Opened local:" + firstImported + " in Shader Editor";
          }
        });
  }
  if (actions.requestAddCustomShaderLayer && !actions.addLayerAssetName.empty() && !project_.compositions.empty()) {
    const int compIdx = std::clamp(selectedCompIdx_, 0, static_cast<int>(project_.compositions.size()) - 1);
    auto el = iota::model::createDefaultElement(iota::model::ElementType::CustomShader);
    el.displayName = actions.addLayerAssetName;
    iota::model::assignAssetToElement(el, "local:" + actions.addLayerAssetName, false);
    auto& elems = project_.compositions[static_cast<size_t>(compIdx)].elements;
    elems.push_back(std::move(el));
    setSingleSelection(compIdx, static_cast<int>(elems.size()) - 1);
    pushUndoState("Add CustomShader Layer");
    statusBanner_ = "Added CustomShader layer for local:" + actions.addLayerAssetName;
  }
  if (!actions.statusMessage.empty()) {
    statusBanner_ = actions.statusMessage;
  }
  if (!actions.requestOpenUrl.empty()) {
    openExternalUrl(actions.requestOpenUrl);
  }
}

void EditorApp::runLuaScriptAndApply(std::string_view code, const std::string& label) {
  iota::script::ScriptContext ctx;
  ctx.project = &project_;
  ctx.activeCompIndex = selectedCompIdx_;
  ctx.selectedElemIndex = selectedElemIdx_;
  ctx.playheadTimeSec = audio_.hasTrack() ? audio_.currentTimeSeconds() : transport_.totalTimeSec();
  ctx.audioDurationSec = audio_.hasTrack() ? audio_.durationSeconds() : 0.0;
  ctx.audioSampleRate = audio_.hasTrack() ? audio_.sampleRate() : 44100;
  ctx.audioChannels = 2;
  ctx.audioTitle = audio_.hasTrack() ? audio_.currentTitle() : "";

  const auto result = iota::script::runScript(code, ctx, label);
  scriptEditor_.appendRunResult(result, label);

  if (!result.ok) {
    statusBanner_ = "Script error (" + label + "): " + result.error;
    return;
  }

  if (result.mutated) {
    clampSelectionToProject();
    clearTimelineSelection();
    renderer_.invalidateLocalAssets();
    pushUndoState("Run Script: " + label);
  }
  statusBanner_ = result.mutated
      ? ("Script '" + label + "' applied (" + std::to_string(static_cast<int>(result.elapsedMs)) + " ms)")
      : ("Script '" + label + "' finished (" + std::to_string(static_cast<int>(result.elapsedMs)) + " ms)");
}

void EditorApp::openScriptsFolderPickerAndSave(bool installStarters) {
  auto chosen = platform::showSelectFolderDialog(window_, "Choose Iota Studio Scripts Folder");
  if (!chosen.has_value()) {
    return;
  }
  std::error_code ec;
  std::filesystem::create_directories(*chosen, ec);
  projectLibrary_.setScriptsDirectory(iota::core::pathToUtf8(*chosen));
  projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
  scriptEditor_.setScriptsDirectory(*chosen);
  int installed = 0;
  if (installStarters) {
    installed = iota::script::installStarterScripts(*chosen, false);
    scriptEditor_.refreshFileList();
  }
  statusBanner_ = "Scripts folder set to " + iota::core::pathToUtf8(*chosen) +
      (installed > 0 ? (" (installed " + std::to_string(installed) + " starter scripts)") : "");
  if (pendingOpenScriptEditorAfterSetup_) {
    showScriptEditorPanel_ = true;
    pendingOpenScriptEditorAfterSetup_ = false;
  }
}

void EditorApp::drawScriptEditorPanel() {
  ScriptEditorActions actions;
  scriptEditor_.render(project_, showScriptEditorPanel_, frameStats_.lastError, codeFont_, actions);
  if (actions.requestRun) {
    runLuaScriptAndApply(actions.runCode, actions.runChunkName);
  }
  if (actions.requestChangeFolder) {
    openScriptsFolderPickerAndSave(false);
  }
  if (actions.liveScriptModified) {
    pushUndoState("Edit Live Script");
  }
  if (!actions.statusMessage.empty()) {
    statusBanner_ = actions.statusMessage;
  }
}

void EditorApp::drawScriptsFolderSetupModal() {
  if (showScriptsFolderSetupModal_) {
    ImGui::OpenPopup("Choose Scripts Folder");
    showScriptsFolderSetupModal_ = false;
  }

  if (!ImGui::BeginPopupModal("Choose Scripts Folder", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    return;
  }

  ImGui::TextWrapped(
      "Choose a folder where Iota Studio will store and load your Lua (.lua) automation scripts.");
  ImGui::Spacing();
  ImGui::Checkbox("Install 6 bundled starter scripts (retime_outro.lua, fit_to_audio.lua, etc.)",
                  &pendingInstallStarters_);
  ImGui::Spacing();

  if (ImGui::Button("Choose Folder...", ImVec2(150.0f, 0.0f))) {
    const bool starters = pendingInstallStarters_;
    ImGui::CloseCurrentPopup();
    openScriptsFolderPickerAndSave(starters);
  }
  ImGui::SameLine();
  if (ImGui::Button("Use Default Folder", ImVec2(160.0f, 0.0f))) {
    const auto defDir = iota::preset_io::ProjectLibrary::defaultScriptsDirectory();
    std::error_code ec;
    std::filesystem::create_directories(defDir, ec);
    projectLibrary_.setScriptsDirectory(iota::core::pathToUtf8(defDir));
    projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
    scriptEditor_.setScriptsDirectory(defDir);
    int installed = 0;
    if (pendingInstallStarters_) {
      installed = iota::script::installStarterScripts(defDir, false);
      scriptEditor_.refreshFileList();
    }
    statusBanner_ = "Scripts folder set to " + iota::core::pathToUtf8(defDir) +
        (installed > 0 ? (" (installed " + std::to_string(installed) + " starter scripts)") : "");
    if (pendingOpenScriptEditorAfterSetup_) {
      showScriptEditorPanel_ = true;
      pendingOpenScriptEditorAfterSetup_ = false;
    }
    ImGui::CloseCurrentPopup();
  }
  ImGui::SameLine();
  if (ImGui::Button("Cancel", ImVec2(90.0f, 0.0f))) {
    pendingOpenScriptEditorAfterSetup_ = false;
    ImGui::CloseCurrentPopup();
  }

  ImGui::EndPopup();
}

void EditorApp::drawDocsPanel() {
  DocsPanelActions actions;
  renderDocsPanel(showDocsPanel_, docsPanelState_, actions);
  if (!actions.copiedSnippet.empty()) {
    statusBanner_ = "Copied to clipboard: " + actions.copiedSnippet;
  }
}

void EditorApp::drawWelcomePanel() {
  if (!showWelcomePanel_) {
    return;
  }

  WelcomeEditorState ed;
  ed.hasUserAudio = audio_.hasTrack() && !audio_.currentFilePath().empty();
  ed.audioPlaying = audio_.isPlaying();
  if (!project_.compositions.empty()) {
    ed.bloomEnabled = project_.compositions[0].props.getBool("bloomEnabled", false);
  }
  for (const auto& comp : project_.compositions) {
    for (const auto& el : comp.elements) {
      if (el.type == iota::model::ElementType::Bars) {
        ed.hasBarsLayer = true;
      } else if (el.type == iota::model::ElementType::SoundKeys) {
        ed.hasSoundKeys = true;
      }
      if (ed.hasBarsLayer && ed.hasSoundKeys) {
        break;
      }
    }
    if (ed.hasBarsLayer && ed.hasSoundKeys) {
      break;
    }
  }
#ifdef __EMSCRIPTEN__
  ed.isWebBuild = true;
#else
  ed.isWebBuild = false;
#endif
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  ed.exportSupported = true;
  const auto hwCaps = encoderProbe_.snapshot();
  ed.ffmpegProbed = hwCaps.probed;
  ed.ffmpegProbing = encoderProbe_.isProbing();
  ed.ffmpegAvailable = hwCaps.ffmpegAvailable;
  ed.hasHardwareEncoders = hwCaps.hasAnyHardware();
  if (hwCaps.probed) {
    ed.encoderSummary = hwCaps.summaryText();
  }
#else
  ed.exportSupported = false;
#endif

  WelcomePanelActions actions;
  renderWelcomePanel(showWelcomePanel_,
                     welcomePanelState_,
                     ed,
                     projectLibrary_.entries(),
                     projectLibrary_.showWelcomeOnStartup(),
                     actions);

  if (actions.openProjectFile) {
    actionOpenPreset();
  }
  if (actions.openTemplatesModal) {
    projectManagerState_.focusTemplatesTab = true;
    openProjectManagerModal_ = true;
  }
  if (actions.openProjectManager) {
    openProjectManagerModal_ = true;
  }
  if (actions.openRecentProject && !actions.recentProjectPath.empty()) {
    loadProjectFromPath(actions.recentProjectPath);
  }
  if (actions.openAudioFile) {
    actionOpenAudio();
  }
  if (actions.togglePlayPause) {
    if (audio_.isPlaying()) {
      audio_.pause();
    } else if (audio_.hasTrack()) {
      audio_.play();
    }
  }
  if (actions.addBarsLayer && !project_.compositions.empty()) {
    const int targetComp = std::clamp(selectedCompIdx_, 0, static_cast<int>(project_.compositions.size()) - 1);
    auto& elems = project_.compositions[static_cast<size_t>(targetComp)].elements;
    elems.push_back(iota::model::createDefaultElement(iota::model::ElementType::Bars));
    setSingleSelection(targetComp, static_cast<int>(elems.size()) - 1);
    pushUndoState("Add Bars Layer");
  }
  if (actions.enableBloom && !project_.compositions.empty()) {
    auto& comp0 = project_.compositions[0];
    const auto defComp = iota::model::createDefaultComposition(0);
    for (const auto& defItem : defComp.props.items()) {
      if (defItem.entry.groupTag == "3_hdrPost" && !comp0.props.contains(defItem.key)) {
        comp0.props.items().push_back(defItem);
      }
    }
    comp0.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
    comp0.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
    pushUndoState("Enable HDR Bloom");
  }
  if (actions.openSoundKeysPanel) {
    showSoundKeysPanel_ = true;
  }
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  if (actions.requestFfmpegProbe) {
    if (!encoderProbe_.isProbing()) {
      encoderProbe_.startAsync();
    }
  }
  if (actions.openExportModal) {
    openExportModal_ = true;
  }
#endif
  if (actions.openDocsTopic) {
    showDocsPanel_ = true;
    docsPanelState_.openTopic(actions.docsTopic);
  }
  if (actions.openDocsElement) {
    openDocsForElement(actions.docsElement);
  }
  if (!actions.openExternalUrl.empty()) {
    openExternalUrl(actions.openExternalUrl);
  }
  if (actions.showOnStartupChanged) {
    projectLibrary_.setShowWelcomeOnStartup(actions.newShowOnStartup);
    persistDiscordSettings();
  }
}

void EditorApp::openDocsForElement(iota::model::ElementType type) {
  showDocsPanel_ = true;
  docsPanelState_.openElement(type);
}

void EditorApp::openExternalUrl(const std::string& url) {
  if (!iota::core::isSafeHttpsUrl(url)) {
    statusBanner_ = "Blocked unsafe URL";
    return;
  }
  if (!platform::openExternalUrl(window_, url)) {
    statusBanner_ = "Failed to open browser for link";
  } else {
    statusBanner_ = "Opened link in browser";
  }
}


}  // namespace iota::studio
