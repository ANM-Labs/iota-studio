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

#include "platform_desktop.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/engine/builtin_shader_library.hpp"
#include "iota/engine/shader_params.hpp"
#include "iota/engine/video_decoder.hpp"
#include "iota/preset_io/preset_io.hpp"
#ifdef __EMSCRIPTEN__
#include "iota/rhi/webgl2_device.hpp"
#include <emscripten.h>
#else
#include "iota/rhi/gl45_device.hpp"
#endif

#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <unordered_set>
#include <vector>

namespace iota::studio {


EditorApp::EditorApp() = default;

EditorApp::~EditorApp() {
  shutdown();
}

bool EditorApp::initialize(bool headlessSmokeTest) {
  isSmokeTest_ = headlessSmokeTest;
  if (!glfwInit()) {
    std::cerr << "Failed to initialize GLFW\n";
    return false;
  }

#ifdef __EMSCRIPTEN__
  glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
  int initW = 1280;
  int initH = 720;
  platform::queryWebCanvasSize(initW, initH);
  window_ = glfwCreateWindow(initW, initH, "Iota Studio", nullptr, nullptr);
#else
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_VISIBLE, headlessSmokeTest ? GLFW_FALSE : GLFW_TRUE);
  platform::applyWindowHintsBeforeCreate();

  window_ = glfwCreateWindow(headlessSmokeTest ? 320 : 1600,
                             headlessSmokeTest ? 240 : 940,
                             "Iota Studio",
                             nullptr,
                             nullptr);
#endif
  if (!window_) {
    std::cerr << "Failed to create GLFW OpenGL window\n";
    glfwTerminate();
    return false;
  }

  glfwMakeContextCurrent(window_);
#ifdef GLFW_PLATFORM_WAYLAND
  isWaylandPlatform_ = (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND);
#endif
  if (!headlessSmokeTest && isWaylandPlatform_) {
    waylandPacer_.attach(window_);
  }
  applySwapIntervalForCurrentMode();

  if (!headlessSmokeTest) {
    platform::applyWindowIcon(window_, appIconBig_, appIconSmall_);
  }

  std::string err;
#ifdef __EMSCRIPTEN__
  auto webDev = std::make_unique<iota::rhi::WebGl2RenderDevice>();
  if (!webDev->initialize(&err)) {
    std::cerr << "WebGL2 device init failed: " << err << "\n";
    return false;
  }
  device_ = std::move(webDev);
#else
  auto glDev = std::make_unique<iota::rhi::Gl45RenderDevice>();
  if (!glDev->initialize(&err)) {
    std::cerr << "GL45 device init failed: " << err << "\n";
    return false;
  }
  device_ = std::move(glDev);
#endif
  if (!renderer_.initialize(device_.get(), &err)) {
    std::cerr << "SceneRenderer init failed: " << err << "\n";
    return false;
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  layoutIniPath_ = headlessSmokeTest ? std::string{} : platform::defaultLayoutIniPath();
  io.IniFilename = headlessSmokeTest ? nullptr : layoutIniPath_.c_str();

  applyStudioTheme();

  platform::loadPlatformImGuiFonts(io, codeFont_);

  if (!ImGui_ImplGlfw_InitForOpenGL(window_, true) ||
#ifdef __EMSCRIPTEN__
      !ImGui_ImplOpenGL3_Init("#version 300 es")
#else
      !ImGui_ImplOpenGL3_Init("#version 450")
#endif
  ) {
    std::cerr << "Failed to initialize Dear ImGui GLFW/OpenGL3 backends\n";
    return false;
  }
#ifdef __EMSCRIPTEN__
  ImGui_ImplGlfw_InstallEmscriptenCallbacks(window_, "#canvas");
#endif
  imguiInitialized_ = true;

  if (!headlessSmokeTest) {
    const float rawScale = ImGui_ImplGlfw_GetContentScaleForWindow(window_);
    if (rawScale > 0.0f) {
      applyUiDpiScale(rawScale);
    }
  }

  project_ = iota::model::createStarterProject();
  if (!project_.compositions.empty() && project_.compositions[0].elements.size() > 4) {
    setSingleSelection(0, 4);  // Circular Spectrum default selection
  } else {
    setSingleSelection(0, -1);
  }
  undoStack_.clear(project_);
  loadBundledTemplateCatalog();
  if (!isSmokeTest_) {
    projectLibrary_.load(iota::preset_io::ProjectLibrary::defaultRegistryPath());
    if (!projectLibrary_.scriptsDirectory().empty()) {
      scriptEditor_.setScriptsDirectory(iota::core::pathFromUtf8(projectLibrary_.scriptsDirectory()));
    }
    if (!projectLibrary_.welcomeShown() || projectLibrary_.showWelcomeOnStartup()) {
      showWelcomePanel_ = true;
      welcomePanelState_.focusRequested = true;
      if (!projectLibrary_.welcomeShown()) {
        projectLibrary_.setWelcomeShown(true);
        projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
      }
    }
    lastUserActivityWallSec_ = glfwGetTime();
#ifndef __EMSCRIPTEN__
    discordPresence_.setExpanded(projectLibrary_.discordExpandedPresence());
    discordPresence_.setEnabled(projectLibrary_.discordRichPresenceEnabled());
    updateChecker_.startCheckAsync(IOTA_STUDIO_VERSION,
                                   iota::core::UpdateChecker::kDefaultRepoOwner,
                                   iota::core::UpdateChecker::kDefaultRepoName,
                                   false,
                                   kPreferMcpReleaseAsset);
#endif
  }
#ifdef __EMSCRIPTEN__
  platform::setWebDropHandlers(
      [this](std::filesystem::path dropped) { handleDroppedOrPickedFile(dropped); },
      [this](platform::DecodedAudioPayload payload) {
        loadDecodedAudioTrack(std::move(payload));
      },
      [this](std::string errMsg) { statusBanner_ = "Drop error: " + errMsg; });
#endif
  updateWindowTitle();

  actionLoadBuiltinTestTone(110.0f);
  lastWallTimeSec_ = glfwGetTime();
  return true;
}

void EditorApp::shutdown() {
  if (asyncAlive_) {
    asyncAlive_->store(false, std::memory_order_release);
  }
  discordPresence_.shutdown();
#ifdef IOTA_ENABLE_MCP
  mcpBridgeHost_.stop();
#endif
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  exportSession_.cancel();
  encoderProbe_.cancel();
#endif
  updateChecker_.cancel();
  renderer_.shutdown();
  device_.reset();

  if (imguiInitialized_) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    imguiInitialized_ = false;
  }
  waylandPacer_.detach();
  if (window_) {
    glfwDestroyWindow(window_);
    window_ = nullptr;
    glfwTerminate();
  }
  platform::destroyWindowIcons(appIconBig_, appIconSmall_);
}

void EditorApp::applySwapIntervalForCurrentMode() noexcept {
#ifdef __EMSCRIPTEN__
  return;
#else
  if (!window_) {
    return;
  }
  if (isSmokeTest_ || isWaylandPlatform_) {
    // Avoid blocking indefinitely in eglSwapBuffers() when a Wayland surface is occluded or on another workspace.
    glfwSwapInterval(0);
    if (vsyncMode_ == VSyncMode::Off) {
      waylandPacer_.cancelPendingFrame();
    }
    return;
  }
  switch (vsyncMode_) {
    case VSyncMode::Off:
      glfwSwapInterval(0);
      break;
    case VSyncMode::Adaptive:
      glfwSwapInterval(supportsAdaptiveSwapInterval() ? -1 : 1);
      break;
    case VSyncMode::On:
    default:
      glfwSwapInterval(1);
      break;
  }
#endif
}

int EditorApp::currentTargetFps() const noexcept {
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  return exportCfg_.fps;
#else
  return targetFpsSetting_;
#endif
}

int EditorApp::currentMonitorRefreshRateHz() const noexcept {
  GLFWmonitor* mon = window_ ? glfwGetWindowMonitor(window_) : nullptr;
  if (!mon) {
    mon = glfwGetPrimaryMonitor();
  }
  if (mon) {
    if (const GLFWvidmode* mode = glfwGetVideoMode(mon); mode != nullptr && mode->refreshRate > 0) {
      return std::clamp(mode->refreshRate, 30, 360);
    }
  }
  return 60;
}

void EditorApp::applyUiDpiScale(float scale) {
  const float clamped = std::clamp(scale, 1.0f, 3.0f);
  ImGuiStyle& style = ImGui::GetStyle();
  style = ImGuiStyle();
  applyStudioTheme();
  style.ScaleAllSizes(clamped);
  style.FontScaleDpi = clamped;
  uiDpiScale_ = clamped;
}

void EditorApp::applyStudioTheme() {
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowRounding = 4.0f;
  style.FrameRounding = 3.0f;
  style.GrabRounding = 3.0f;
  style.TabRounding = 3.0f;
  style.ScrollbarRounding = 4.0f;
  style.FramePadding = ImVec2(6.0f, 4.0f);
  style.ItemSpacing = ImVec2(7.0f, 5.0f);

  auto* c = style.Colors;
  c[ImGuiCol_WindowBg] = ImVec4(0.085f, 0.095f, 0.115f, 1.0f);
  c[ImGuiCol_Header] = ImVec4(0.16f, 0.24f, 0.34f, 0.85f);
  c[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.36f, 0.50f, 0.90f);
  c[ImGuiCol_Button] = ImVec4(0.16f, 0.25f, 0.36f, 1.0f);
  c[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.39f, 0.56f, 1.0f);
  c[ImGuiCol_CheckMark] = ImVec4(0.25f, 0.82f, 0.98f, 1.0f);
  c[ImGuiCol_SliderGrab] = ImVec4(0.22f, 0.72f, 0.92f, 1.0f);
  c[ImGuiCol_TabActive] = ImVec4(0.18f, 0.30f, 0.44f, 1.0f);
  c[ImGuiCol_TitleBgActive] = ImVec4(0.11f, 0.14f, 0.19f, 1.0f);
}

void EditorApp::setupDefaultDockLayout(unsigned int dockspaceId, bool forceReset) {
  dockLayoutBuilt_ = true;
  if (!forceReset && !layoutIniPath_.empty() &&
      iota::core::pathExistsNoThrow(iota::core::pathFromUtf8(layoutIniPath_))) {
    return;
  }

  ImGui::DockBuilderRemoveNode(dockspaceId);
  ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetMainViewport()->WorkSize);

  // After Effects-style layout: Project (Left), Viewport (Center), Inspector (Right), Timeline (Bottom)
  ImGuiID dockMain = dockspaceId;
  ImGuiID dockRight = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.26f, nullptr, &dockMain);
  ImGuiID dockBottom = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down, 0.35f, nullptr, &dockMain);
  ImGuiID dockLeft = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left, 0.22f, nullptr, &dockMain);

  ImGui::DockBuilderDockWindow("Project", dockLeft);
  ImGui::DockBuilderDockWindow("Inspector", dockRight);
  ImGui::DockBuilderDockWindow("Shader Editor", dockRight);
  ImGui::DockBuilderDockWindow("Documentation", dockRight);
  ImGui::DockBuilderDockWindow("Timeline", dockBottom);
  ImGui::DockBuilderDockWindow("Sound Keys", dockBottom);
  ImGui::DockBuilderDockWindow("Viewport", dockMain);
  ImGui::DockBuilderFinish(dockspaceId);
}

#ifdef __EMSCRIPTEN__
void EditorApp::emscriptenMainLoop(void* arg) {
  static_cast<EditorApp*>(arg)->tickFrame();
}
#endif

int EditorApp::run() {
#ifdef __EMSCRIPTEN__
  emscripten_set_main_loop_arg(&EditorApp::emscriptenMainLoop, this, 0, 1);
  return 0;
#else
  while (!glfwWindowShouldClose(window_)) {
    tickFrame();
  }
  return 0;
#endif
}

void EditorApp::tickFrame() {
  platform::pollPlatformEvents();

#ifndef __EMSCRIPTEN__
  if (!isSmokeTest_ && window_ && glfwWindowShouldClose(window_) && projectDirty_) {
    glfwSetWindowShouldClose(window_, GLFW_FALSE);
    runOrConfirmUnsaved("Exit Iota Studio", [this]() {
      projectDirty_ = false;
      if (window_) glfwSetWindowShouldClose(window_, GLFW_TRUE);
    });
  }
#endif

  int fbW = 0, fbH = 0;
  glfwGetFramebufferSize(window_, &fbW, &fbH);
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  const bool exportingNow = exportSession_.isActive();
#else
  const bool exportingNow = false;
#endif
#ifndef __EMSCRIPTEN__
  const bool isMinimized = (glfwGetWindowAttrib(window_, GLFW_ICONIFIED) != 0) || fbW <= 0 || fbH <= 0;
  if (isMinimized && !exportingNow) {
    glfwWaitEventsTimeout(0.05);
    lastWallTimeSec_ = glfwGetTime();
#ifdef IOTA_ENABLE_MCP
    pollMcpLiveBridge();
#endif
    updateDiscordPresence(lastWallTimeSec_, true);
    return;
  }

  if (waylandPacer_.isActive() && waylandPacer_.isWaitingForCompositor() &&
      vsyncMode_ != VSyncMode::Off && !exportingNow) {
    waylandPacer_.waitForFrameOrTimeout(50);
    if (waylandPacer_.isWaitingForCompositor()) {
      lastWallTimeSec_ = glfwGetTime();
#ifdef IOTA_ENABLE_MCP
      pollMcpLiveBridge();
#endif
      updateDiscordPresence(lastWallTimeSec_, true);
      return;
    }
  }
#else
  (void)exportingNow;
#endif

  glfwPollEvents();
  const double frameStartWallSec = glfwGetTime();

  const double now = frameStartWallSec;
  const float rawDt = static_cast<float>(now - lastWallTimeSec_);
  lastWallTimeSec_ = now;
  lastFrameDtSec_ = std::clamp(rawDt, 0.0005f, 1.0f);
  const float dt = std::clamp(rawDt, 1.0f / 240.0f, 0.1f);
  totalTimeSec_ += dt;
  if (audio_.isPlaying()) {
    playAccumTimeSec_ += dt;
  }

#ifdef IOTA_ENABLE_VIDEO_EXPORT
  // Progress active offline video export in bounded time slices so GPU encoders run fast and UI stays responsive
  if (exportSession_.isActive()) {
    std::string err;
    const double sliceStart = glfwGetTime();
    int stepped = 0;
    while (exportSession_.isActive() && !exportSession_.isDone() && stepped < 12) {
      if (!exportSession_.stepFrame(*device_, renderer_, project_, audio_, &err)) {
        exportSession_.cancel();
        statusBanner_ = "Export error: " + err;
        exportModalError_ = err;
        break;
      }
      ++stepped;
      if (glfwGetTime() - sliceStart >= 0.025) {
        break;
      }
    }
    if (exportSession_.isActive() && exportSession_.isDone()) {
      std::string finErr;
      if (exportSession_.finish(&finErr)) {
        const std::string doneMsg = "Export finished (" + exportSession_.activeEncoderDisplayName() +
                                    "): " + iota::core::pathToUtf8(exportCfg_.outputPath);
        statusBanner_ = doneMsg;
        exportModalSuccess_ = doneMsg;
        exportModalError_.clear();
      } else {
        statusBanner_ = "Export finish error: " + finErr;
        exportModalError_ = finErr;
      }
    }
  } else
#endif
  {
#ifdef IOTA_ENABLE_MCP
    pollMcpLiveBridge();
#endif
    int vpCompIdx = iota::model::resolveMainCompositionIndex(project_);
    if (!project_.compositions.empty()) {
      if (viewportCompLocked_) {
        const int pinnedIdx = iota::model::findCompositionIndexById(project_, viewportCompId_);
        if (pinnedIdx >= 0) {
          vpCompIdx = pinnedIdx;
        } else {
          viewportCompLocked_ = false;
          vpCompIdx = std::clamp(timelineState_.activeCompIdx, 0, static_cast<int>(project_.compositions.size()) - 1);
          viewportCompId_ = project_.compositions[static_cast<size_t>(vpCompIdx)].id;
        }
      } else {
        vpCompIdx = std::clamp(timelineState_.activeCompIdx, 0, static_cast<int>(project_.compositions.size()) - 1);
        viewportCompId_ = project_.compositions[static_cast<size_t>(vpCompIdx)].id;
      }
    }
    const int vpNatW = iota::model::effectiveCompositionWidth(project_, vpCompIdx);
    const int vpNatH = iota::model::effectiveCompositionHeight(project_, vpCompIdx);

    float previewScale = 1.0f;
    if (previewScaleMode_ == PreviewScaleMode::Scale75) {
      previewScale = 0.75f;
    } else if (previewScaleMode_ == PreviewScaleMode::Scale50) {
      previewScale = 0.50f;
    } else if (previewScaleMode_ == PreviewScaleMode::AutoFitViewport &&
               lastViewportAvailW_ > 8.0f && lastViewportAvailH_ > 8.0f) {
      const float fitScale = std::min(lastViewportAvailW_ / static_cast<float>(std::max(1, vpNatW)),
                                      lastViewportAvailH_ / static_cast<float>(std::max(1, vpNatH)));
      previewScale = std::clamp(fitScale, 0.25f, 1.0f);
    }
    lastLiveRenderW_ = std::max(64, (static_cast<int>(std::lround(static_cast<float>(vpNatW) * previewScale)) + 1) & ~1);
    lastLiveRenderH_ = std::max(64, (static_cast<int>(std::lround(static_cast<float>(vpNatH) * previewScale)) + 1) & ~1);

    // Loop playback inside active Work Area (AE B/N region)
    if (audio_.isPlaying() && project_.metadata.workAreaLoop &&
        (project_.metadata.workAreaStartSec >= 0.0 || project_.metadata.workAreaEndSec >= 0.0)) {
      const double waStart = std::max(0.0, project_.metadata.workAreaStartSec);
      const double waEnd = (project_.metadata.workAreaEndSec >= 0.0)
                               ? project_.metadata.workAreaEndSec
                               : audio_.durationSeconds();
      if (waEnd > waStart + 0.05 && audio_.currentTimeSeconds() >= waEnd) {
        audio_.seekSeconds(waStart);
        renderer_.resetSimulation();
      }
    }

    iota::engine::FrameTiming timing;
    timing.dt = dt;
    timing.totalTimeSec = totalTimeSec_;
    timing.playAccumTimeSec = playAccumTimeSec_;
    timing.isExporting = false;
    timing.visOffsetMs = visOffsetMs_;
    timing.fxaaEnabled = fxaaEnabled_;
    timing.fpsStat = ImGui::GetIO().Framerate;
    timing.targetCompositionId = viewportCompId_;
    renderer_.renderFrame(project_, audio_, timing, lastLiveRenderW_, lastLiveRenderH_, {}, &frameStats_);
  }

  if (!isSmokeTest_) {
    const float rawScale = ImGui_ImplGlfw_GetContentScaleForWindow(window_);
    if (rawScale > 0.0f) {
      const float clamped = std::clamp(rawScale, 1.0f, 3.0f);
      if (std::abs(clamped - uiDpiScale_) > 0.05f) {
        applyUiDpiScale(clamped);
      }
    }
  }

  const double uiCpuStartWallSec = glfwGetTime();
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();
  handleShortcuts();

  const ImGuiID dockId = ImGui::DockSpaceOverViewport(
      0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
  if (!dockLayoutBuilt_ || requestResetDockLayout_) {
    setupDefaultDockLayout(dockId, requestResetDockLayout_);
    requestResetDockLayout_ = false;
  }

  drawMenuBar();
  drawViewportPanel();
  drawAssetBrowserPanel();
  drawInspectorPanel();
  drawShaderEditorPanel();
  drawScriptEditorPanel();
  drawDocsPanel();
  drawWelcomePanel();
  drawAudioTimelinePanel();
  drawSoundKeysPanel();
  drawProjectManagerModal();
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  drawExportModal();
#endif
  drawUpdateModal();
  drawVizImportNoticeModal();
  drawUnsavedConfirmModal();
  drawScriptsFolderSetupModal();

#ifndef __EMSCRIPTEN__
  {
    const ImGuiIO& io = ImGui::GetIO();
    const bool focused = (glfwGetWindowAttrib(window_, GLFW_FOCUSED) != 0);
    bool hasMouseBtn = false;
    for (int i = 0; i < ImGuiMouseButton_COUNT; ++i) {
      if (io.MouseDown[i]) {
        hasMouseBtn = true;
        break;
      }
    }
    const bool mouseMoved = (std::abs(io.MouseDelta.x) > 1.0f || std::abs(io.MouseDelta.y) > 1.0f);
    const bool wheelMoved = (io.MouseWheel != 0.0f || io.MouseWheelH != 0.0f);
    const bool keyOrText = (io.InputQueueCharacters.Size > 0 || io.KeyCtrl || io.KeyAlt || io.KeyShift);
    if (focused && (hasMouseBtn || mouseMoved || wheelMoved || keyOrText || ImGui::IsAnyItemActive())) {
      lastUserActivityWallSec_ = now;
    }
  }
  updateDiscordPresence(now, false);
#endif

  ImGui::Render();
  lastUiCpuMs_ = static_cast<float>(std::max(0.0, (glfwGetTime() - uiCpuStartWallSec) * 1000.0));

  glfwGetFramebufferSize(window_, &fbW, &fbH);
#ifndef __EMSCRIPTEN__
  const bool useWaylandVblank =
      waylandPacer_.isActive() && vsyncMode_ != VSyncMode::Off && !exportingNow;
#else
  const bool useWaylandVblank = false;
#endif
  if (fbW > 0 && fbH > 0) {
    device_->bindRenderTarget({}, fbW, fbH);
    device_->clear(0.05f, 0.055f, 0.07f, 1.0f);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (useWaylandVblank) {
      waylandPacer_.armBeforeSwap();
    }
    glfwSwapBuffers(window_);
  }

#ifndef __EMSCRIPTEN__
  if (useWaylandVblank) {
    waylandPacer_.waitForFrameOrTimeout(50);
  } else if (isWaylandPlatform_ && vsyncMode_ != VSyncMode::Off && !exportingNow) {
    const double targetFrameSec = 1.0 / static_cast<double>(currentMonitorRefreshRateHz());
    for (;;) {
      const double remaining = targetFrameSec - (glfwGetTime() - frameStartWallSec);
      if (remaining <= 0.001) {
        break;
      }
      const double sliceSec = std::min(remaining, 0.008);
      std::this_thread::sleep_for(
          std::chrono::microseconds(static_cast<int64_t>(sliceSec * 1000000.0)));
      glfwPollEvents();
    }
  }
#endif
}

int EditorApp::runSmokeTest() {
  for (int i = 0; i < 5; ++i) {
    iota::engine::FrameTiming timing;
    timing.dt = 1.0f / 60.0f;
    timing.totalTimeSec = static_cast<double>(i + 1) * (1.0 / 60.0);
    timing.playAccumTimeSec = timing.totalTimeSec;
    timing.isExporting = true;
    timing.fxaaEnabled = true;

    const auto rt = renderer_.renderFrame(project_, audio_, timing, 640, 360, {}, &frameStats_);
    if (!rt) {
      std::cerr << "[smoke-test] SceneRenderer returned null target on frame " << i << "\n";
      return 2;
    }
  }

  std::vector<uint8_t> pixels;
  int rw = 0, rh = 0;
  if (!device_->readRenderTargetRgba(renderer_.finalRenderTarget(), rw, rh, pixels, true) ||
      rw != 640 || rh != 360 || pixels.size() != static_cast<size_t>(640 * 360 * 4)) {
    std::cerr << "[smoke-test] Pixel readback mismatch\n";
    return 3;
  }

  // Verify non-empty rendered output
  uint64_t colorSum = 0;
  for (size_t i = 0; i < pixels.size(); i += 4) {
    colorSum += pixels[i] + pixels[i + 1] + pixels[i + 2];
  }
  if (colorSum == 0) {
    std::cerr << "[smoke-test] Rendered output was completely black\n";
    return 4;
  }

  const double uiCpuStartWallSec = glfwGetTime();
  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();
  const ImGuiID dockId = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
  setupDefaultDockLayout(dockId);
  drawMenuBar();
  drawViewportPanel();
  drawAssetBrowserPanel();
  drawInspectorPanel();
  drawAudioTimelinePanel();
  drawSoundKeysPanel();
  ImGui::Render();
  lastUiCpuMs_ = static_cast<float>(std::max(0.0, (glfwGetTime() - uiCpuStartWallSec) * 1000.0));
  device_->bindRenderTarget({}, 320, 240);
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

  std::cout << "[smoke-test] OK draws=" << frameStats_.drawCalls
            << " comps=" << frameStats_.compositionsRendered
            << " beat=" << frameStats_.beat << "\n";
  return 0;
}

void EditorApp::handleShortcuts() {
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  if (exportSession_.isActive()) return;
#endif
  ImGuiIO& io = ImGui::GetIO();
  if (io.WantTextInput || shaderEditor_.isFocused() || scriptEditor_.isFocused() ||
      ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
    return;
  }

  if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S)) {
    saveProjectAsDialog("iota");
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S)) {
    saveCurrentProject();
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O)) {
    actionOpenPreset();
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N)) {
    openProjectManagerModal_ = true;
  } else if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Y) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)))) {
    actionRedo();
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) {
    actionUndo();
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_C)) {
    actionPrecomposeSelection();
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_D)) {
    actionSplitSelectedLayers();
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C)) {
    if (timelineState_.windowFocused && !timelineState_.selectedKeys.empty()) {
      actionCopyTimelineKeyframes();
    } else {
      actionCopySelection();
    }
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_X)) {
    if (timelineState_.windowFocused && !timelineState_.selectedKeys.empty()) {
      actionCopyTimelineKeyframes();
      actionDeleteTimelineKeyframes();
    } else {
      actionCutSelection();
    }
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V)) {
    if (timelineState_.windowFocused && !timelineState_.keyframeClipboard.items.empty()) {
      actionPasteTimelineKeyframes();
    } else {
      actionPasteClipboard();
    }
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D)) {
    actionDuplicateSelection();
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A) &&
             (timelineState_.windowFocused || hierarchyState_.windowFocused)) {
    if (timelineState_.windowFocused &&
        (timelineState_.graphEditorActive || !timelineState_.selectedKeys.empty())) {
      timelineState_.selectedKeys.clear();
      const int activeCi = timelineState_.activeCompIdx;
      for (int ti = 0; ti < static_cast<int>(project_.desktopTracks.size()); ++ti) {
        const auto& tr = project_.desktopTracks[static_cast<size_t>(ti)];
        if (tr.compositionIndex != activeCi) continue;
        for (int ki = 0; ki < static_cast<int>(tr.keyframes.size()); ++ki) {
          timelineState_.selectedKeys.push_back({ti, ki});
        }
      }
      timelineState_.syncPrimaryKeyFromSelection();
    } else if (selectedCompIdx_ >= 0 && selectedCompIdx_ < static_cast<int>(project_.compositions.size())) {
      const int n = static_cast<int>(project_.compositions[static_cast<size_t>(selectedCompIdx_)].elements.size());
      std::vector<iota::model::ElementRef> allRefs;
      allRefs.reserve(static_cast<size_t>(n));
      for (int ei = 0; ei < n; ++ei) {
        allRefs.push_back({selectedCompIdx_, ei});
      }
      hierarchyState_.setSelection(allRefs, selectedCompIdx_);
      syncSelectionFromHierarchy();
    }
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
    actionNudgeSelection(+1, true);
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    actionNudgeSelection(-1, true);
  } else if (io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
    actionNudgeSelection(+1, false);
  } else if (io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    actionNudgeSelection(-1, false);
  } else if (ImGui::IsKeyPressed(ImGuiKey_Delete) ||
             (timelineState_.windowFocused && !timelineState_.selectedKeys.empty() &&
              ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
    if (timelineState_.windowFocused && !timelineState_.selectedKeys.empty()) {
      actionDeleteTimelineKeyframes();
    } else {
      actionDeleteSelection();
    }
  } else if (ImGui::IsKeyPressed(ImGuiKey_F1)) {
    showDocsPanel_ = !showDocsPanel_;
    if (showDocsPanel_) {
      docsPanelState_.focusRequested = true;
    }
  } else if (ImGui::IsKeyPressed(ImGuiKey_F2)) {
    if (timelineState_.windowFocused &&
        timelineState_.activeCompIdx == selectedCompIdx_ &&
        selectedElemIdx_ >= 0 &&
        selectedCompIdx_ >= 0 &&
        selectedCompIdx_ < static_cast<int>(project_.compositions.size()) &&
        selectedElemIdx_ < static_cast<int>(project_.compositions[static_cast<size_t>(selectedCompIdx_)].elements.size())) {
      timelineState_.renamingLayer = true;
      timelineState_.renameElemIdx = selectedElemIdx_;
      timelineState_.renameFocusPending = true;
      std::snprintf(timelineState_.renameBuf, sizeof(timelineState_.renameBuf), "%s",
                    project_.compositions[static_cast<size_t>(selectedCompIdx_)]
                        .elements[static_cast<size_t>(selectedElemIdx_)]
                        .displayName.c_str());
    } else {
      hierarchyState_.beginRenameCurrent(project_);
    }
  } else if (ImGui::IsKeyPressed(ImGuiKey_F3)) {
    perfOverlay_.cycleMode();
  } else if (ImGui::IsKeyPressed(ImGuiKey_F4)) {
    timelineState_.showModesColumn = !timelineState_.showModesColumn;
    statusBanner_ = timelineState_.showModesColumn ? "Timeline: Blend Modes" : "Timeline: Layer Switches";
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_K)) {
    if (!timelineState_.selectedKeys.empty()) {
      timelineState_.graphEditor.openVelocityModal = true;
    }
  } else if (ImGui::IsKeyPressed(ImGuiKey_F9)) {
    if (io.KeyCtrl && io.KeyShift) {
      actionApplyEasyEase(iota::model::KeyframeEasing::EaseOut);
    } else if (io.KeyShift) {
      actionApplyEasyEase(iota::model::KeyframeEasing::EaseIn);
    } else if (!io.KeyCtrl && !io.KeyAlt) {
      actionApplyEasyEase(iota::model::KeyframeEasing::EaseInOut);
    }
  } else if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
    if (audio_.isPlaying()) audio_.pause();
    else audio_.play();
  } else if (!io.KeyCtrl && !io.KeySuper) {
    const int step = io.KeyShift ? 10 : 1;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_PageUp)) {
      actionStepFrames(-step);
    } else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_PageDown)) {
      actionStepFrames(+step);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_J)) {
      actionJumpToAdjacentKeyframe(false);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_K)) {
      actionJumpToAdjacentKeyframe(true);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_P)) {
      actionRevealLayerProperty("position", io.KeyShift);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_S)) {
      actionRevealLayerProperty("scale", io.KeyShift);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_R)) {
      actionRevealLayerProperty("rotation", io.KeyShift);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_T)) {
      actionRevealLayerProperty("opacity", io.KeyShift);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_U)) {
      actionToggleRevealAnimated();
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_B)) {
      const double nowSec = std::max(0.0, audio_.currentTimeSeconds());
      const double dur = std::max(10.0, audio_.durationSeconds());
      const double curEnd = (project_.metadata.workAreaEndSec >= 0.0) ? project_.metadata.workAreaEndSec : dur;
      project_.metadata.workAreaStartSec = std::clamp(nowSec, 0.0, std::max(0.0, curEnd - 0.1));
      if (project_.metadata.workAreaEndSec < 0.0) project_.metadata.workAreaEndSec = dur;
      pushUndoState("Set Work Area Start");
      statusBanner_ = "Work Area Start set";
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_N)) {
      const double nowSec = std::max(0.1, audio_.currentTimeSeconds());
      const double curStart = (project_.metadata.workAreaStartSec >= 0.0) ? project_.metadata.workAreaStartSec : 0.0;
      if (project_.metadata.workAreaStartSec < 0.0) project_.metadata.workAreaStartSec = 0.0;
      project_.metadata.workAreaEndSec = std::max(curStart + 0.1, nowSec);
      pushUndoState("Set Work Area End");
      statusBanner_ = "Work Area End set";
    } else if (!io.KeyAlt && (ImGui::IsKeyPressed(ImGuiKey_M) || ImGui::IsKeyPressed(ImGuiKey_KeypadMultiply))) {
      iota::model::TimelineMarker mk;
      mk.timeSec = std::max(0.0, audio_.currentTimeSeconds());
      mk.label = "Marker " + std::to_string(project_.metadata.markers.size() + 1);
      project_.metadata.markers.push_back(std::move(mk));
      std::sort(project_.metadata.markers.begin(), project_.metadata.markers.end(),
                [](const auto& a, const auto& b) { return a.timeSec < b.timeSec; });
      pushUndoState("Add Timeline Marker");
      statusBanner_ = "Added Timeline Marker";
    } else if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) {
      actionTrimOrAlignLayer(false, !io.KeyAlt);
    } else if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) {
      actionTrimOrAlignLayer(true, !io.KeyAlt);
    }
  }
}

void EditorApp::syncSelectionFromHierarchy() {
  hierarchyState_.clampToProject(project_);
  selectedCompIdx_ = hierarchyState_.primaryCompIdx;
  selectedElemIdx_ = hierarchyState_.primaryElemIdx;
}

void EditorApp::setSingleSelection(int compIdx, int elemIdx) {
  if (elemIdx >= 0) {
    hierarchyState_.selectSingleElement(compIdx, elemIdx);
  } else {
    hierarchyState_.selectComposition(compIdx);
  }
  syncSelectionFromHierarchy();
}

void EditorApp::clampSelectionToProject() {
  syncSelectionFromHierarchy();
}

bool EditorApp::hasHierarchyClipboard(bool forceRefresh) const {
  if (hierarchyClipboard_.kind != iota::model::HierarchyClipboard::Kind::Empty) {
    return true;
  }
  if (!imguiInitialized_) {
    return false;
  }
  const double now = ImGui::GetTime();
  if (forceRefresh || (now - lastClipboardProbeTime_) >= 0.75 || now < lastClipboardProbeTime_) {
    lastClipboardProbeTime_ = now;
    cachedSystemClipboardValid_ = false;
    if (const char* txt = ImGui::GetClipboardText(); txt != nullptr && *txt != '\0') {
      cachedSystemClipboardValid_ = iota::preset_io::parseHierarchyClipboardFromJson(txt).has_value();
    }
  }
  return cachedSystemClipboardValid_;
}

void EditorApp::clearTimelineSelection() {
  timelineState_.selectedKeys.clear();
  timelineState_.selTrackIdx = -1;
  timelineState_.selKeyIdx = -1;
  timelineState_.dragKind = TimelinePanelState::DragKind::None;
}

void EditorApp::actionUndo() {
  if (const auto* snap = undoStack_.undo()) {
    const bool assetsChanged = !iota::model::localAssetsEqual(project_.localAssets, snap->localAssets);
    project_ = *snap;
    if (assetsChanged) {
      renderer_.invalidateLocalAssets();
    }
    clampSelectionToProject();
    clearTimelineSelection();
    projectDirty_ = true;
    updateWindowTitle();
    statusBanner_ = "Undo";
  }
}

void EditorApp::actionRedo() {
  if (const auto* snap = undoStack_.redo()) {
    const bool assetsChanged = !iota::model::localAssetsEqual(project_.localAssets, snap->localAssets);
    project_ = *snap;
    if (assetsChanged) {
      renderer_.invalidateLocalAssets();
    }
    clampSelectionToProject();
    clearTimelineSelection();
    projectDirty_ = true;
    updateWindowTitle();
    statusBanner_ = "Redo";
  }
}

void EditorApp::actionCopySelection() {
  iota::model::HierarchyClipboard clip;
  std::string banner;
  if (!hierarchyState_.selectedElements.empty()) {
    clip = iota::model::copyElements(project_, hierarchyState_.selectedElements);
    if (clip.kind != iota::model::HierarchyClipboard::Kind::Empty) {
      banner = "Copied " + std::to_string(clip.elements.size()) + " layer(s)";
    }
  } else if (selectedCompIdx_ >= 0 && selectedCompIdx_ < static_cast<int>(project_.compositions.size())) {
    clip = iota::model::copyComposition(project_, selectedCompIdx_);
    if (clip.kind != iota::model::HierarchyClipboard::Kind::Empty) {
      banner = "Copied Composition " + std::to_string(selectedCompIdx_);
    }
  }
  if (clip.kind == iota::model::HierarchyClipboard::Kind::Empty) return;

  hierarchyClipboard_ = std::move(clip);
  lastClipboardProbeTime_ = -10.0;
  if (imguiInitialized_) {
    const std::string jsonTxt = iota::preset_io::serializeHierarchyClipboardToJson(hierarchyClipboard_);
    if (!jsonTxt.empty()) ImGui::SetClipboardText(jsonTxt.c_str());
  }
  statusBanner_ = std::move(banner);
}

void EditorApp::actionCutSelection() {
  if (hierarchyState_.selectedElements.empty()) return;
  std::vector<iota::model::ElementRef> unlocked;
  for (const auto& r : hierarchyState_.selectedElements) {
    if (r.compIdx >= 0 && r.compIdx < static_cast<int>(project_.compositions.size())) {
      const auto& elems = project_.compositions[static_cast<size_t>(r.compIdx)].elements;
      if (r.elemIdx >= 0 && r.elemIdx < static_cast<int>(elems.size()) &&
          !elems[static_cast<size_t>(r.elemIdx)].props.getBool("locked", false)) {
        unlocked.push_back(r);
      }
    }
  }
  if (unlocked.empty()) {
    statusBanner_ = "Layer is locked (unlock in Timeline Switches to edit)";
    return;
  }
  std::optional<iota::model::ElementRef> fallbackSel;
  auto clip = iota::model::cutElements(project_, unlocked, &fallbackSel);
  if (clip.kind != iota::model::HierarchyClipboard::Kind::Empty) {
    const size_t nCut = clip.elements.size();
    hierarchyClipboard_ = std::move(clip);
    lastClipboardProbeTime_ = -10.0;
    if (imguiInitialized_) {
      const std::string jsonTxt = iota::preset_io::serializeHierarchyClipboardToJson(hierarchyClipboard_);
      if (!jsonTxt.empty()) ImGui::SetClipboardText(jsonTxt.c_str());
    }
    if (fallbackSel.has_value()) {
      setSingleSelection(fallbackSel->compIdx, fallbackSel->elemIdx);
    } else {
      clampSelectionToProject();
    }
    pushUndoState(nCut == 1 ? "Cut Layer" : "Cut Layers");
    statusBanner_ = "Cut " + std::to_string(nCut) + " layer(s)";
  }
}

void EditorApp::actionPasteClipboard() {
  iota::model::HierarchyClipboard effective = hierarchyClipboard_;
  if (imguiInitialized_) {
    if (const char* txt = ImGui::GetClipboardText(); txt != nullptr && *txt != '\0') {
      if (auto parsed = iota::preset_io::parseHierarchyClipboardFromJson(txt)) {
        effective = std::move(*parsed);
      }
    }
  }
  if (effective.kind == iota::model::HierarchyClipboard::Kind::Empty || project_.compositions.empty()) {
    return;
  }

  const int dstComp = std::clamp(selectedCompIdx_, 0, static_cast<int>(project_.compositions.size()) - 1);
  int insertAt = -1;
  if (effective.kind == iota::model::HierarchyClipboard::Kind::Elements && selectedElemIdx_ >= 0) {
    insertAt = selectedElemIdx_ + 1;
  }
  const auto pasted = iota::model::pasteClipboard(project_, effective, dstComp, insertAt, false);
  if (!pasted.empty()) {
    if (effective.kind == iota::model::HierarchyClipboard::Kind::Composition) {
      setSingleSelection(pasted.front().compIdx, -1);
      pushUndoState("Paste Composition");
      statusBanner_ = "Pasted Composition " + std::to_string(pasted.front().compIdx);
    } else {
      hierarchyState_.setSelection(pasted, dstComp);
      syncSelectionFromHierarchy();
      pushUndoState(pasted.size() == 1 ? "Paste Layer" : "Paste Layers");
      statusBanner_ = "Pasted " + std::to_string(pasted.size()) + " layer(s)";
    }
  }
}

void EditorApp::actionDuplicateSelection() {
  if (!hierarchyState_.selectedElements.empty()) {
    const auto dups = iota::model::duplicateElements(project_, hierarchyState_.selectedElements);
    if (!dups.empty()) {
      hierarchyState_.setSelection(dups, selectedCompIdx_);
      syncSelectionFromHierarchy();
      pushUndoState(dups.size() == 1 ? "Duplicate Layer" : "Duplicate Layers");
      statusBanner_ = "Duplicated " + std::to_string(dups.size()) + " layer(s)";
    }
  } else if (selectedCompIdx_ >= 0 && selectedCompIdx_ < static_cast<int>(project_.compositions.size())) {
    const int newCompIdx = iota::model::duplicateComposition(project_, selectedCompIdx_);
    if (newCompIdx >= 0) {
      setSingleSelection(newCompIdx, -1);
      pushUndoState("Duplicate Composition");
      statusBanner_ = "Duplicated Composition [" + std::to_string(newCompIdx) + "]";
    }
  }
}

void EditorApp::actionDeleteSelection() {
  if (!hierarchyState_.selectedElements.empty()) {
    std::vector<iota::model::ElementRef> unlocked;
    for (const auto& r : hierarchyState_.selectedElements) {
      if (r.compIdx >= 0 && r.compIdx < static_cast<int>(project_.compositions.size())) {
        const auto& elems = project_.compositions[static_cast<size_t>(r.compIdx)].elements;
        if (r.elemIdx >= 0 && r.elemIdx < static_cast<int>(elems.size()) &&
            !elems[static_cast<size_t>(r.elemIdx)].props.getBool("locked", false)) {
          unlocked.push_back(r);
        }
      }
    }
    if (unlocked.empty()) {
      statusBanner_ = "Layer is locked (unlock in Timeline Switches to edit)";
      return;
    }
    const size_t nDel = unlocked.size();
    if (const auto fallback = iota::model::deleteElements(project_, unlocked)) {
      setSingleSelection(fallback->compIdx, fallback->elemIdx);
      pushUndoState(nDel == 1 ? "Delete Layer" : "Delete Layers");
      statusBanner_ = "Deleted " + std::to_string(nDel) + " layer(s)";
    }
  } else if (selectedCompIdx_ > 0 && selectedCompIdx_ < static_cast<int>(project_.compositions.size())) {
    const int deletedIdx = selectedCompIdx_;
    if (iota::model::deleteComposition(project_, deletedIdx)) {
      setSingleSelection(std::max(0, deletedIdx - 1), -1);
      pushUndoState("Delete Composition");
      statusBanner_ = "Deleted Composition " + std::to_string(deletedIdx);
    }
  }
}

void EditorApp::actionPrecomposeSelection() {
  int srcComp = -1;
  if (!hierarchyState_.allSelectedInSameComp(&srcComp) || hierarchyState_.selectedElements.empty()) {
    return;
  }
  std::vector<int> indices;
  indices.reserve(hierarchyState_.selectedElements.size());
  for (const auto& r : hierarchyState_.selectedElements) {
    indices.push_back(r.elemIdx);
  }
  const auto res = iota::model::precomposeElements(project_, srcComp, indices);
  if (res.newCompIdx >= 0 && res.hostLayerRef.elemIdx >= 0) {
    setSingleSelection(res.hostLayerRef.compIdx, res.hostLayerRef.elemIdx);
    pushUndoState("Pre-Compose Layers");
    statusBanner_ = "Pre-composed into Composition " + std::to_string(res.newCompIdx);
  }
}

void EditorApp::actionNudgeSelection(int delta, bool toBoundary) {
  if (hierarchyState_.selectedElements.empty()) return;
  const auto moved = toBoundary
                         ? iota::model::moveElementsToBoundary(project_, hierarchyState_.selectedElements, delta < 0)
                         : iota::model::nudgeElements(project_, hierarchyState_.selectedElements, delta);
  if (!moved.empty() && moved != hierarchyState_.selectedElements) {
    hierarchyState_.setSelection(moved, selectedCompIdx_);
    syncSelectionFromHierarchy();
    pushUndoState(toBoundary ? (delta > 0 ? "Move Layer to Top" : "Move Layer to Bottom")
                             : (delta > 0 ? "Move Layer Up" : "Move Layer Down"));
  }
}

void EditorApp::actionSplitSelectedLayers() {
  if (project_.compositions.empty()) return;
  const int ci = std::clamp(timelineState_.activeCompIdx, 0,
                            static_cast<int>(project_.compositions.size()) - 1);
  const double compStartSec = std::max(
      0.0, static_cast<double>(project_.compositions[static_cast<size_t>(ci)].props.getFloat("startOffsetSec", 0.0f)));
  const double compLocalPosSec = std::max(0.0, audio_.currentTimeSeconds() - compStartSec);

  std::vector<iota::model::ElementRef> rawSources = hierarchyState_.selectedElements;
  if (rawSources.empty() && selectedElemIdx_ >= 0) {
    rawSources.push_back({selectedCompIdx_, selectedElemIdx_});
  }
  std::vector<iota::model::ElementRef> sources;
  for (const auto& r : rawSources) {
    if (r.compIdx >= 0 && r.compIdx < static_cast<int>(project_.compositions.size())) {
      const auto& elems = project_.compositions[static_cast<size_t>(r.compIdx)].elements;
      if (r.elemIdx >= 0 && r.elemIdx < static_cast<int>(elems.size()) &&
          !elems[static_cast<size_t>(r.elemIdx)].props.getBool("locked", false)) {
        sources.push_back(r);
      }
    }
  }
  if (sources.empty() && !rawSources.empty()) {
    statusBanner_ = "Layer is locked (unlock in Timeline Switches to edit)";
    return;
  }
  const auto created = iota::model::splitElementsAtTime(project_, sources, compLocalPosSec);
  if (!created.empty()) {
    hierarchyState_.setSelection(created, created.front().compIdx);
    syncSelectionFromHierarchy();
    pushUndoState(created.size() == 1 ? "Split Layer" : "Split Layers");
    statusBanner_ = "Split " + std::to_string(created.size()) + " layer(s)";
  } else {
    statusBanner_ = "Move playhead inside a trimmable layer to split";
  }
}

void EditorApp::actionCopyTimelineKeyframes() {
  if (timelineState_.selectedKeys.empty()) return;
  double minT = 1e12;
  std::vector<TimelinePanelState::CopiedKeyframeItem> items;
  for (const auto& s : timelineState_.selectedKeys) {
    if (s.trackIdx < 0 || s.trackIdx >= static_cast<int>(project_.desktopTracks.size())) continue;
    const auto& tr = project_.desktopTracks[static_cast<size_t>(s.trackIdx)];
    if (s.keyIdx < 0 || s.keyIdx >= static_cast<int>(tr.keyframes.size())) continue;
    const auto& kf = tr.keyframes[static_cast<size_t>(s.keyIdx)];
    minT = std::min(minT, kf.timeSec);
    items.push_back({tr.propertyPath, tr.valueType, kf.timeSec, kf});
  }
  if (items.empty()) return;
  for (auto& item : items) {
    item.relTimeSec = std::max(0.0, item.relTimeSec - minT);
  }
  std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
    return a.relTimeSec < b.relTimeSec;
  });
  timelineState_.keyframeClipboard.items = std::move(items);
  statusBanner_ = "Copied " + std::to_string(timelineState_.keyframeClipboard.items.size()) + " keyframe(s)";
}

void EditorApp::actionPasteTimelineKeyframes() {
  if (timelineState_.keyframeClipboard.items.empty() || project_.compositions.empty()) return;
  const int dstCompIdx = std::clamp(timelineState_.activeCompIdx, 0,
                                    static_cast<int>(project_.compositions.size()) - 1);
  const auto& comp = project_.compositions[static_cast<size_t>(dstCompIdx)];
  const int dstElemIdx = (selectedCompIdx_ == dstCompIdx && selectedElemIdx_ >= 0 &&
                          selectedElemIdx_ < static_cast<int>(comp.elements.size()))
                             ? selectedElemIdx_
                             : -1;
  const double compStartSec = std::max(
      0.0, static_cast<double>(comp.props.getFloat("startOffsetSec", 0.0f)));
  const double playLocal = std::max(0.0, audio_.currentTimeSeconds() - compStartSec);
  const double tol = iota::model::keyframeTimeToleranceForFps(static_cast<double>(currentTargetFps()));

  struct PastedRef {
    std::string propPath;
    double timeSec = 0.0;
  };
  std::vector<PastedRef> pastedRefs;
  pastedRefs.reserve(timelineState_.keyframeClipboard.items.size());

  for (const auto& item : timelineState_.keyframeClipboard.items) {
    iota::model::Keyframe kf = item.keyframe;
    kf.timeSec = std::max(0.0, playLocal + item.relTimeSec);
    if (auto* existingTr = iota::model::findKeyframeTrackMut(
            project_.desktopTracks, dstCompIdx, dstElemIdx, item.propertyPath)) {
      const int hit = iota::model::findKeyframeIndexAtTime(*existingTr, kf.timeSec, tol);
      if (hit >= 0) {
        kf.timeSec = existingTr->keyframes[static_cast<size_t>(hit)].timeSec;
        existingTr->keyframes[static_cast<size_t>(hit)] = kf;
      } else {
        iota::model::upsertKeyframe(
            project_.desktopTracks, dstCompIdx, dstElemIdx, item.propertyPath, item.valueType, kf);
      }
    } else {
      iota::model::upsertKeyframe(
          project_.desktopTracks, dstCompIdx, dstElemIdx, item.propertyPath, item.valueType, kf);
    }
    pastedRefs.push_back({item.propertyPath, kf.timeSec});
  }

  auto& rev = timelineState_.layerReveal[makeTimelineOwnerKey(dstCompIdx, dstElemIdx)];
  rev.expanded = true;

  timelineState_.selectedKeys.clear();
  for (const auto& pr : pastedRefs) {
    if (const auto* tr = iota::model::findKeyframeTrack(
            project_.desktopTracks, dstCompIdx, dstElemIdx, pr.propPath)) {
      const int ti = static_cast<int>(tr - project_.desktopTracks.data());
      const int ki = iota::model::findKeyframeIndexAtTime(*tr, pr.timeSec, 1e-4);
      if (ki >= 0 && !timelineState_.isKeySelected(ti, ki)) {
        timelineState_.selectedKeys.push_back({ti, ki});
      }
    }
  }
  timelineState_.syncPrimaryKeyFromSelection();
  pushUndoState("Paste Keyframes");
  statusBanner_ = "Pasted " + std::to_string(pastedRefs.size()) + " keyframe(s)";
}

void EditorApp::actionDeleteTimelineKeyframes() {
  if (timelineState_.selectedKeys.empty()) return;
  std::map<int, std::vector<int>> byTrackDesc;
  for (const auto& s : timelineState_.selectedKeys) {
    if (s.trackIdx >= 0 && s.trackIdx < static_cast<int>(project_.desktopTracks.size())) {
      byTrackDesc[s.trackIdx].push_back(s.keyIdx);
    }
  }
  size_t deletedCount = 0;
  for (auto& [ti, kis] : byTrackDesc) {
    auto& kfs = project_.desktopTracks[static_cast<size_t>(ti)].keyframes;
    std::sort(kis.rbegin(), kis.rend());
    kis.erase(std::unique(kis.begin(), kis.end()), kis.end());
    for (int ki : kis) {
      if (ki >= 0 && ki < static_cast<int>(kfs.size())) {
        kfs.erase(kfs.begin() + ki);
        ++deletedCount;
      }
    }
  }
  project_.desktopTracks.erase(
      std::remove_if(project_.desktopTracks.begin(), project_.desktopTracks.end(),
                     [](const iota::model::KeyframeTrack& tr) { return tr.keyframes.empty(); }),
      project_.desktopTracks.end());
  timelineState_.clearKeySelection();
  if (deletedCount > 0) {
    pushUndoState(deletedCount == 1 ? "Delete Keyframe" : "Delete Keyframes");
    statusBanner_ = "Deleted " + std::to_string(deletedCount) + " keyframe(s)";
  }
}

void EditorApp::actionApplyEasyEase(iota::model::KeyframeEasing easing) {
  if (timelineState_.selectedKeys.empty()) return;
  bool changed = false;
  for (const auto& s : timelineState_.selectedKeys) {
    if (s.trackIdx < 0 || s.trackIdx >= static_cast<int>(project_.desktopTracks.size())) continue;
    auto& tr = project_.desktopTracks[static_cast<size_t>(s.trackIdx)];
    if (s.keyIdx < 0 || s.keyIdx >= static_cast<int>(tr.keyframes.size())) continue;
    iota::model::applyKeyframeEasingPreset(tr, s.keyIdx, easing);
    changed = true;
  }
  if (changed) {
    if (timelineState_.graphEditor.autoFitY) {
      timelineState_.graphEditor.fitYRequested = true;
    }
    pushUndoState("Set Easy Ease");
    statusBanner_ = std::string("Keyframe Easing: ") + std::string(iota::model::keyframeEasingToString(easing));
  }
}

void EditorApp::actionJumpToAdjacentKeyframe(bool next) {
  if (project_.compositions.empty()) return;
  const int ci = std::clamp(timelineState_.activeCompIdx, 0,
                            static_cast<int>(project_.compositions.size()) - 1);
  const auto& comp = project_.compositions[static_cast<size_t>(ci)];
  const double compStartSec = std::max(
      0.0, static_cast<double>(comp.props.getFloat("startOffsetSec", 0.0f)));
  const double playLocal = std::max(0.0, audio_.currentTimeSeconds() - compStartSec);
  const double eps = iota::model::keyframeTimeToleranceForFps(static_cast<double>(currentTargetFps())) * 0.5;

  int filterElem = (selectedCompIdx_ == ci && selectedElemIdx_ >= 0) ? selectedElemIdx_ : -2;
  auto found = next
                   ? iota::model::findNextKeyframeTime(project_.desktopTracks, ci, filterElem, {}, playLocal, eps)
                   : iota::model::findPrevKeyframeTime(project_.desktopTracks, ci, filterElem, {}, playLocal, eps);
  if (!found.has_value() && filterElem != -2) {
    found = next
                ? iota::model::findNextKeyframeTime(project_.desktopTracks, ci, -2, {}, playLocal, eps)
                : iota::model::findPrevKeyframeTime(project_.desktopTracks, ci, -2, {}, playLocal, eps);
  }
  if (found.has_value()) {
    const double gTarget = std::max(0.0, *found + compStartSec);
    audio_.seekSeconds(gTarget);
    playAccumTimeSec_ = gTarget;
    renderer_.resetSimulation();
  }
}

void EditorApp::actionStepFrames(int deltaFrames) {
  const int fps = std::max(1, currentTargetFps());
  const double dur = audio_.durationSeconds();
  double target = std::max(0.0, audio_.currentTimeSeconds() + static_cast<double>(deltaFrames) / static_cast<double>(fps));
  if (dur > 0.0) {
    target = std::min(target, dur);
  }
  audio_.seekSeconds(target);
  playAccumTimeSec_ = target;
  renderer_.resetSimulation();
}

void EditorApp::actionRevealLayerProperty(std::string_view propName, bool additive) {
  if (project_.compositions.empty()) return;
  const int ci = std::clamp(timelineState_.activeCompIdx, 0,
                            static_cast<int>(project_.compositions.size()) - 1);
  std::vector<int> targets;
  for (const auto& r : hierarchyState_.selectedElements) {
    if (r.compIdx == ci && r.elemIdx >= 0) targets.push_back(r.elemIdx);
  }
  if (targets.empty() && selectedCompIdx_ == ci && selectedElemIdx_ >= 0) {
    targets.push_back(selectedElemIdx_);
  }
  for (int ei : targets) {
    const uint64_t oKey = makeTimelineOwnerKey(ci, ei);
    auto& rev = timelineState_.layerReveal[oKey];
    const bool alreadySingleTarget =
        (!additive && rev.expanded && !rev.onlyAnimated && !rev.showTransform &&
         rev.pinnedProps.size() == 1 && rev.pinnedProps.count(std::string(propName)) > 0);
    if (alreadySingleTarget) {
      rev.expanded = false;
      rev.pinnedProps.clear();
    } else {
      rev.expanded = true;
      rev.onlyAnimated = false;
      rev.showTransform = false;
      if (!additive) rev.pinnedProps.clear();
      rev.pinnedProps.insert(std::string(propName));
    }
  }
}

void EditorApp::actionToggleRevealAnimated() {
  if (project_.compositions.empty()) return;
  const int ci = std::clamp(timelineState_.activeCompIdx, 0,
                            static_cast<int>(project_.compositions.size()) - 1);
  const int nElems = static_cast<int>(project_.compositions[static_cast<size_t>(ci)].elements.size());
  std::vector<int> targets;
  for (const auto& r : hierarchyState_.selectedElements) {
    if (r.compIdx == ci && r.elemIdx >= 0 && r.elemIdx < nElems) targets.push_back(r.elemIdx);
  }
  if (targets.empty()) {
    for (int ei = 0; ei < nElems; ++ei) targets.push_back(ei);
  }

  bool anyOpenAnim = false;
  for (int ei : targets) {
    const auto it = timelineState_.layerReveal.find(makeTimelineOwnerKey(ci, ei));
    if (it != timelineState_.layerReveal.end() && it->second.expanded && it->second.onlyAnimated) {
      anyOpenAnim = true;
      break;
    }
  }

  for (int ei : targets) {
    bool hasTracks = false;
    for (const auto& tr : project_.desktopTracks) {
      if (tr.compositionIndex == ci && tr.elementIndex == ei && !tr.keyframes.empty()) {
        hasTracks = true;
        break;
      }
    }
    auto& rev = timelineState_.layerReveal[makeTimelineOwnerKey(ci, ei)];
    if (anyOpenAnim) {
      rev.expanded = false;
    } else if (hasTracks) {
      rev.expanded = true;
      rev.onlyAnimated = true;
    }
  }
}

void EditorApp::actionTrimOrAlignLayer(bool isOut, bool alignInsteadOfTrim) {
  if (project_.compositions.empty()) return;
  const int ci = std::clamp(timelineState_.activeCompIdx, 0,
                            static_cast<int>(project_.compositions.size()) - 1);
  auto& comp = project_.compositions[static_cast<size_t>(ci)];
  const int nElems = static_cast<int>(comp.elements.size());
  const double compStartSec = std::max(0.0, static_cast<double>(comp.props.getFloat("startOffsetSec", 0.0f)));
  const double playLocal = std::max(0.0, audio_.currentTimeSeconds() - compStartSec);
  const float playF = static_cast<float>(playLocal);

  std::vector<int> targets;
  for (const auto& r : hierarchyState_.selectedElements) {
    if (r.compIdx == ci && r.elemIdx >= 0 && r.elemIdx < nElems) targets.push_back(r.elemIdx);
  }
  if (targets.empty() && selectedCompIdx_ == ci && selectedElemIdx_ >= 0 && selectedElemIdx_ < nElems) {
    targets.push_back(selectedElemIdx_);
  }

  bool changed = false;
  bool sawLocked = false;
  for (int ei : targets) {
    auto& el = comp.elements[static_cast<size_t>(ei)];
    if (el.props.getBool("locked", false)) {
      sawLocked = true;
      continue;
    }
    if (!iota::model::elementSupportsTimelineTrim(el.type)) continue;
    const float curIn = std::max(0.0f, el.props.getFloat("inPointSec", 0.0f));
    const float curOut = el.props.getFloat("outPointSec", -1.0f);
    if (!alignInsteadOfTrim) {
      if (!isOut) {
        const float newIn = (curOut >= 0.0f) ? std::min(playF, std::max(0.0f, curOut - 0.05f)) : playF;
        el.props.setFloat("inPointSec", newIn, 0.0f, 3600.0f, "9_timeline");
        changed = true;
      } else {
        const float newOut = std::max(curIn + 0.05f, playF);
        el.props.setFloat("outPointSec", newOut, -1.0f, 3600.0f, "9_timeline");
        changed = true;
      }
    } else {
      if (!isOut) {
        const double shift = playLocal - static_cast<double>(curIn);
        el.props.setFloat("inPointSec", playF, 0.0f, 3600.0f, "9_timeline");
        if (curOut >= 0.0f) {
          el.props.setFloat("outPointSec", std::max(playF + 0.05f, curOut + static_cast<float>(shift)),
                            -1.0f, 3600.0f, "9_timeline");
        }
        iota::model::shiftLayerKeyframes(project_.desktopTracks, ci, ei, shift);
        changed = true;
      } else if (curOut >= 0.0f) {
        const double shift = playLocal - static_cast<double>(curOut);
        const float nextIn = std::max(0.0f, curIn + static_cast<float>(shift));
        el.props.setFloat("inPointSec", nextIn, 0.0f, 3600.0f, "9_timeline");
        el.props.setFloat("outPointSec", std::max(nextIn + 0.05f, playF), -1.0f, 3600.0f, "9_timeline");
        iota::model::shiftLayerKeyframes(project_.desktopTracks, ci, ei, shift);
        changed = true;
      }
    }
  }
  if (changed) {
    pushUndoState(alignInsteadOfTrim ? (isOut ? "Align Layer Out-Point" : "Align Layer In-Point")
                                     : (isOut ? "Trim Layer Out-Point" : "Trim Layer In-Point"));
  } else if (sawLocked) {
    statusBanner_ = "Layer is locked (unlock in Timeline Switches to edit)";
  }
}

void EditorApp::pushUndoState(std::string label) {
  undoStack_.pushSnapshot(std::move(label), project_);
  projectDirty_ = true;
  updateWindowTitle();
}


void EditorApp::drawViewportPanel() {
  ImGui::Begin("Viewport");

  // --- Independent Viewport Composition Selector & Lock Pin ---
  int vpCompIdx = iota::model::findCompositionIndexById(project_, viewportCompId_);
  if (vpCompIdx < 0 && !project_.compositions.empty()) {
    vpCompIdx = iota::model::resolveMainCompositionIndex(project_);
    viewportCompId_ = project_.compositions[static_cast<size_t>(vpCompIdx)].id;
  }
  const int vpNatW = iota::model::effectiveCompositionWidth(project_, vpCompIdx);
  const int vpNatH = iota::model::effectiveCompositionHeight(project_, vpCompIdx);
  const int vpNatFps = iota::model::effectiveCompositionFps(project_, vpCompIdx);

  if (!project_.compositions.empty() && vpCompIdx >= 0) {
    const auto& curVpComp = project_.compositions[static_cast<size_t>(vpCompIdx)];
    const bool isMain = (curVpComp.id == project_.metadata.mainCompositionId);
    const std::string vpLabel = curVpComp.displayName + (isMain ? " [Main]" : "");
    ImGui::SetNextItemWidth(200.0f);
    if (ImGui::BeginCombo("##vp_comp_sel", vpLabel.c_str())) {
      for (int ci = 0; ci < static_cast<int>(project_.compositions.size()); ++ci) {
        const auto& c = project_.compositions[static_cast<size_t>(ci)];
        const bool cMain = (c.id == project_.metadata.mainCompositionId);
        const std::string itemLbl = "[" + std::to_string(ci) + "] " + c.displayName + (cMain ? " [Main]" : "");
        if (ImGui::Selectable(itemLbl.c_str(), ci == vpCompIdx)) {
          viewportCompId_ = c.id;
          if (!viewportCompLocked_) {
            timelineState_.activeCompIdx = ci;
            hierarchyState_.selectComposition(ci);
            timelineState_.lastSyncedSelectedCompIdx = ci;
            syncSelectionFromHierarchy();
          }
        }
      }
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (viewportCompLocked_) {
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.50f, 0.72f, 1.0f));
    }
    if (ImGui::SmallButton(viewportCompLocked_ ? "Locked" : "Lock")) {
      viewportCompLocked_ = !viewportCompLocked_;
      if (viewportCompLocked_) {
        viewportCompId_ = curVpComp.id;
      }
    }
    if (viewportCompLocked_) ImGui::PopStyleColor();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
      ImGui::SetTooltip("Lock Viewport to this composition while editing other compositions in the Timeline");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%dx%d @ %dfps", vpNatW, vpNatH, vpNatFps);
  }

  const ImVec2 winPos = ImGui::GetWindowPos();
  const ImVec2 contentMin = ImGui::GetWindowContentRegionMin();
  const ImVec2 contentStart(winPos.x + contentMin.x, winPos.y + contentMin.y);
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  lastViewportAvailW_ = avail.x;
  lastViewportAvailH_ = avail.y;
  const auto tex = renderer_.finalOutputTexture();
  if (tex && avail.x > 8.0f && avail.y > 8.0f) {
    const float srcAspect = static_cast<float>(std::max(1, vpNatW)) / static_cast<float>(std::max(1, vpNatH));
    float drawW = avail.x;
    float drawH = drawW / srcAspect;
    if (drawH > avail.y) {
      drawH = avail.y;
      drawW = drawH * srcAspect;
    }
    const float padX = std::max(0.0f, (avail.x - drawW) * 0.5f);
    const float padY = std::max(0.0f, (avail.y - drawH) * 0.5f);
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + padX, ImGui::GetCursorPosY() + padY));

    const auto glId = static_cast<ImTextureID>(device_->nativeTextureId(tex));
    // OpenGL FBO color attachment has V=1 at screen top
    ImGui::Image(glId, ImVec2(drawW, drawH), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
  } else {
    ImGui::TextDisabled("No active render target.");
  }
  if (perfOverlay_.isVisible()) {
    PerfOverlayInputs perfIn;
    perfIn.frameDtSec = lastFrameDtSec_;
    perfIn.smoothedFps = ImGui::GetIO().Framerate;
    perfIn.uiCpuMs = lastUiCpuMs_;
    perfIn.nowWallSec = lastWallTimeSec_;
    perfIn.liveRenderW = lastLiveRenderW_;
    perfIn.liveRenderH = lastLiveRenderH_;
    perfIn.projectW = previewWidth_;
    perfIn.projectH = previewHeight_;
    perfIn.targetFps = currentTargetFps();
    switch (previewScaleMode_) {
      case PreviewScaleMode::Scale75: perfIn.previewScaleLabel = "75%"; break;
      case PreviewScaleMode::Scale50: perfIn.previewScaleLabel = "50%"; break;
      case PreviewScaleMode::AutoFitViewport: perfIn.previewScaleLabel = "Auto"; break;
      case PreviewScaleMode::Full100:
      default: perfIn.previewScaleLabel = "100%"; break;
    }
#ifdef __EMSCRIPTEN__
    perfIn.vsyncLabel = "Browser";
#else
    switch (vsyncMode_) {
      case VSyncMode::Off: perfIn.vsyncLabel = "NoVSync"; break;
      case VSyncMode::Adaptive: perfIn.vsyncLabel = "Adaptive"; break;
      case VSyncMode::On:
      default: perfIn.vsyncLabel = "VSync"; break;
    }
#endif
    perfIn.fxaaEnabled = fxaaEnabled_;
    perfIn.totalCompositions = static_cast<int>(project_.compositions.size());

    std::unordered_set<const uint8_t*> seenAssets;
    seenAssets.reserve(project_.localAssets.size());
    uint64_t assetBytes = 0;
    for (const auto& [name, bytes] : project_.localAssets) {
      (void)name;
      if (bytes.empty()) continue;
      if (seenAssets.insert(bytes.data()).second) {
        assetBytes += static_cast<uint64_t>(bytes.size());
      }
    }
    perfIn.uniqueLocalAssetsBytes = assetBytes;
    perfIn.localAssetCount = static_cast<int>(seenAssets.size());

    perfIn.audioLoaded = audio_.hasTrack();
    perfIn.audioPlaying = audio_.isPlaying();
    perfIn.audioSampleRate = audio_.sampleRate();
    perfIn.renderStats = &frameStats_;
    perfIn.device = device_.get();

    perfOverlay_.update(perfIn);
    perfOverlay_.draw(ImGui::GetWindowDrawList(), contentStart, avail, perfIn);
  }
  ImGui::End();
}

void EditorApp::drawHierarchyPanel() {
  HierarchyActions actions;
  renderHierarchyPanel(project_, hierarchyState_, hasHierarchyClipboard(), actions);
  syncSelectionFromHierarchy();
  if (!actions.statusMessage.empty()) {
    statusBanner_ = actions.statusMessage;
  }
  if (actions.undoSnapshotNeeded) {
    pushUndoState(actions.editLabel.empty() ? "Modify Hierarchy" : actions.editLabel);
  }
  if (actions.requestCopy) actionCopySelection();
  if (actions.requestCut) actionCutSelection();
  if (actions.requestPaste) actionPasteClipboard();
  if (actions.requestDuplicate) actionDuplicateSelection();
  if (actions.requestDelete) actionDeleteSelection();
  if (actions.requestPrecompose) actionPrecomposeSelection();
}


}  // namespace iota::studio
