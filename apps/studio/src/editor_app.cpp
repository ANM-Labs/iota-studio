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

namespace {

class ImGuiSystemClipboard final : public iota::editor_core::ISystemClipboard {
 public:
  explicit ImGuiSystemClipboard(bool active) noexcept : active_(active) {}

  [[nodiscard]] std::string readText() const override {
    if (!active_) return {};
    const char* txt = ImGui::GetClipboardText();
    return (txt != nullptr) ? std::string(txt) : std::string{};
  }

  void writeText(std::string_view text) override {
    if (!active_) return;
    std::string nulTerminated(text);
    ImGui::SetClipboardText(nulTerminated.c_str());
  }

 private:
  bool active_ = false;
};

}  // namespace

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
  registerEditorCommands();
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
  if (!isSmokeTest_ && window_ && glfwWindowShouldClose(window_) && document_.isDirty()) {
    glfwSetWindowShouldClose(window_, GLFW_FALSE);
    runOrConfirmUnsaved("Exit Iota Studio", [this]() {
      document_.setDirty(false);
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
  transport_.advanceFrame(dt, audio_.isPlaying());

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
    int vpCompIdx = viewportTarget_.resolveCompositionIndex(project_, timelineState_.activeCompIdx);
    if (vpCompIdx < 0) {
      vpCompIdx = iota::model::resolveMainCompositionIndex(project_);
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
    if (transport_.enforceWorkAreaLoop(audio_, project_.metadata)) {
      renderer_.resetSimulation();
    }

    iota::engine::FrameTiming timing;
    timing.dt = dt;
    timing.totalTimeSec = transport_.totalTimeSec();
    timing.playAccumTimeSec = transport_.playAccumTimeSec();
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

void EditorApp::registerEditorCommands() {
  namespace cmd = iota::editor_core::cmd;
  commands_.clear();
  commands_.registerCommand({std::string(cmd::kFileNew), "New / Project Manager", "File", "Ctrl+N",
                             nullptr, [this]() { openProjectManagerModal_ = true; }});
  commands_.registerCommand({std::string(cmd::kFileOpen), "Open Project / Preset", "File", "Ctrl+O",
                             nullptr, [this]() { actionOpenPreset(); }});
  commands_.registerCommand({std::string(cmd::kFileSave), "Save Project", "File", "Ctrl+S",
                             nullptr, [this]() { saveCurrentProject(); }});
  commands_.registerCommand({std::string(cmd::kFileSaveAs), "Save Project As", "File", "Ctrl+Shift+S",
                             nullptr, [this]() { saveProjectAsDialog("iota"); }});

  commands_.registerCommand({std::string(cmd::kEditUndo), "Undo", "Edit", "Ctrl+Z",
                             [this]() { return undoStack_.canUndo(); }, [this]() { actionUndo(); }});
  commands_.registerCommand({std::string(cmd::kEditRedo), "Redo", "Edit", "Ctrl+Y",
                             [this]() { return undoStack_.canRedo(); }, [this]() { actionRedo(); }});
  commands_.registerCommand({std::string(cmd::kEditCopy), "Copy", "Edit", "Ctrl+C",
                             nullptr, [this]() {
                               if (timelineState_.windowFocused && !timelineState_.selectedKeys.empty()) {
                                 actionCopyTimelineKeyframes();
                               } else {
                                 actionCopySelection();
                               }
                             }});
  commands_.registerCommand({std::string(cmd::kEditCut), "Cut", "Edit", "Ctrl+X",
                             nullptr, [this]() {
                               if (timelineState_.windowFocused && !timelineState_.selectedKeys.empty()) {
                                 actionCopyTimelineKeyframes();
                                 actionDeleteTimelineKeyframes();
                               } else {
                                 actionCutSelection();
                               }
                             }});
  commands_.registerCommand({std::string(cmd::kEditPaste), "Paste", "Edit", "Ctrl+V",
                             nullptr, [this]() {
                               if (timelineState_.windowFocused && clipboard_.hasKeyframes()) {
                                 actionPasteTimelineKeyframes();
                               } else {
                                 actionPasteClipboard();
                               }
                             }});
  commands_.registerCommand({std::string(cmd::kEditDuplicate), "Duplicate", "Edit", "Ctrl+D",
                             nullptr, [this]() { actionDuplicateSelection(); }});
  commands_.registerCommand({std::string(cmd::kEditDelete), "Delete", "Edit", "Del",
                             nullptr, [this]() {
                               if (timelineState_.windowFocused && !timelineState_.selectedKeys.empty()) {
                                 actionDeleteTimelineKeyframes();
                               } else {
                                 actionDeleteSelection();
                               }
                             }});
  commands_.registerCommand({std::string(cmd::kEditPrecompose), "Pre-Compose Layers", "Edit", "Ctrl+Shift+C",
                             nullptr, [this]() { actionPrecomposeSelection(); }});
  commands_.registerCommand({std::string(cmd::kEditSplitLayer), "Split Layer at Playhead", "Edit", "Ctrl+Shift+D",
                             nullptr, [this]() { actionSplitSelectedLayers(); }});
  commands_.registerCommand({std::string(cmd::kEditNudgeUp), "Move Layer Up", "Edit", "Ctrl+Up",
                             nullptr, [this]() { actionNudgeSelection(+1, false); }});
  commands_.registerCommand({std::string(cmd::kEditNudgeDown), "Move Layer Down", "Edit", "Ctrl+Down",
                             nullptr, [this]() { actionNudgeSelection(-1, false); }});
  commands_.registerCommand({std::string(cmd::kEditMoveTop), "Move Layer to Top", "Edit", "Ctrl+Shift+Up",
                             nullptr, [this]() { actionNudgeSelection(+1, true); }});
  commands_.registerCommand({std::string(cmd::kEditMoveBottom), "Move Layer to Bottom", "Edit", "Ctrl+Shift+Down",
                             nullptr, [this]() { actionNudgeSelection(-1, true); }});

  commands_.registerCommand({std::string(cmd::kTimelineTogglePlay), "Play / Pause", "Timeline", "Space",
                             nullptr, [this]() { transport_.togglePlayPause(audio_); }});
  commands_.registerCommand({std::string(cmd::kTimelineStepPrevFrame), "Step Back 1 Frame", "Timeline", "Left",
                             nullptr, [this]() { actionStepFrames(-1); }});
  commands_.registerCommand({std::string(cmd::kTimelineStepNextFrame), "Step Forward 1 Frame", "Timeline", "Right",
                             nullptr, [this]() { actionStepFrames(+1); }});
  commands_.registerCommand({std::string(cmd::kTimelineStepPrev10Frames), "Step Back 10 Frames", "Timeline", "Shift+Left",
                             nullptr, [this]() { actionStepFrames(-10); }});
  commands_.registerCommand({std::string(cmd::kTimelineStepNext10Frames), "Step Forward 10 Frames", "Timeline", "Shift+Right",
                             nullptr, [this]() { actionStepFrames(+10); }});
  commands_.registerCommand({std::string(cmd::kTimelineJumpPrevKey), "Jump to Previous Keyframe", "Timeline", "J",
                             nullptr, [this]() { actionJumpToAdjacentKeyframe(false); }});
  commands_.registerCommand({std::string(cmd::kTimelineJumpNextKey), "Jump to Next Keyframe", "Timeline", "K",
                             nullptr, [this]() { actionJumpToAdjacentKeyframe(true); }});
  commands_.registerCommand({std::string(cmd::kTimelineEasyEase), "Easy Ease", "Timeline", "F9",
                             nullptr, [this]() { actionApplyEasyEase(iota::model::KeyframeEasing::EaseInOut); }});
  commands_.registerCommand({std::string(cmd::kTimelineEasyEaseIn), "Easy Ease In", "Timeline", "Shift+F9",
                             nullptr, [this]() { actionApplyEasyEase(iota::model::KeyframeEasing::EaseIn); }});
  commands_.registerCommand({std::string(cmd::kTimelineEasyEaseOut), "Easy Ease Out", "Timeline", "Ctrl+Shift+F9",
                             nullptr, [this]() { actionApplyEasyEase(iota::model::KeyframeEasing::EaseOut); }});
  commands_.registerCommand({std::string(cmd::kTimelineSetWorkAreaStart), "Set Work Area Start", "Timeline", "B",
                             nullptr, [this]() {
                               applyEditResult(iota::editor_core::edits::setWorkAreaBound(
                                   project_, false, audio_.currentTimeSeconds(), audio_.durationSeconds()));
                             }});
  commands_.registerCommand({std::string(cmd::kTimelineSetWorkAreaEnd), "Set Work Area End", "Timeline", "N",
                             nullptr, [this]() {
                               applyEditResult(iota::editor_core::edits::setWorkAreaBound(
                                   project_, true, audio_.currentTimeSeconds(), audio_.durationSeconds()));
                             }});
  commands_.registerCommand({std::string(cmd::kTimelineAddMarker), "Add Timeline Marker", "Timeline", "M",
                             nullptr, [this]() {
                               applyEditResult(iota::editor_core::edits::addTimelineMarker(
                                   project_, audio_.currentTimeSeconds()));
                             }});
  commands_.registerCommand({std::string(cmd::kTimelineTrimIn), "Trim Layer In-Point", "Timeline", "Alt+[",
                             nullptr, [this]() { actionTrimOrAlignLayer(false, false); }});
  commands_.registerCommand({std::string(cmd::kTimelineTrimOut), "Trim Layer Out-Point", "Timeline", "Alt+]",
                             nullptr, [this]() { actionTrimOrAlignLayer(true, false); }});
  commands_.registerCommand({std::string(cmd::kTimelineAlignIn), "Align Layer In-Point", "Timeline", "[",
                             nullptr, [this]() { actionTrimOrAlignLayer(false, true); }});
  commands_.registerCommand({std::string(cmd::kTimelineAlignOut), "Align Layer Out-Point", "Timeline", "]",
                             nullptr, [this]() { actionTrimOrAlignLayer(true, true); }});

  commands_.registerCommand({std::string(cmd::kViewToggleDocs), "Toggle Documentation", "View", "F1",
                             nullptr, [this]() {
                               showDocsPanel_ = !showDocsPanel_;
                               if (showDocsPanel_) docsPanelState_.focusRequested = true;
                             }});
  commands_.registerCommand({std::string(cmd::kViewCyclePerfOverlay), "Cycle Performance Overlay", "View", "F3",
                             nullptr, [this]() { perfOverlay_.cycleMode(); }});
  commands_.registerCommand({std::string(cmd::kViewToggleTimelineModes), "Toggle Timeline Modes / Switches", "View", "F4",
                             nullptr, [this]() {
                               timelineState_.showModesColumn = !timelineState_.showModesColumn;
                               statusBanner_ = timelineState_.showModesColumn ? "Timeline: Blend Modes" : "Timeline: Layer Switches";
                             }});
}

void EditorApp::applyEditResult(const iota::editor_core::EditResult& res) {
  if (res.selectionChanged) {
    syncSelectionFromHierarchy();
  }
  if (!res.statusMessage.empty()) {
    statusBanner_ = res.statusMessage;
  }
  if (res.mutated) {
    pushUndoState(res.undoLabel.empty() ? "Edit" : res.undoLabel);
  }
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
  namespace cmd = iota::editor_core::cmd;

  if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S)) {
    commands_.execute(cmd::kFileSaveAs);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S)) {
    commands_.execute(cmd::kFileSave);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O)) {
    commands_.execute(cmd::kFileOpen);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N)) {
    commands_.execute(cmd::kFileNew);
  } else if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Y) || (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)))) {
    commands_.execute(cmd::kEditRedo);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) {
    commands_.execute(cmd::kEditUndo);
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_C)) {
    commands_.execute(cmd::kEditPrecompose);
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_D)) {
    commands_.execute(cmd::kEditSplitLayer);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C)) {
    commands_.execute(cmd::kEditCopy);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_X)) {
    commands_.execute(cmd::kEditCut);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V)) {
    commands_.execute(cmd::kEditPaste);
  } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D)) {
    commands_.execute(cmd::kEditDuplicate);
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
    commands_.execute(cmd::kEditMoveTop);
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    commands_.execute(cmd::kEditMoveBottom);
  } else if (io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
    commands_.execute(cmd::kEditNudgeUp);
  } else if (io.KeyCtrl && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
    commands_.execute(cmd::kEditNudgeDown);
  } else if (ImGui::IsKeyPressed(ImGuiKey_Delete) ||
             (timelineState_.windowFocused && !timelineState_.selectedKeys.empty() &&
              ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
    commands_.execute(cmd::kEditDelete);
  } else if (ImGui::IsKeyPressed(ImGuiKey_F1)) {
    commands_.execute(cmd::kViewToggleDocs);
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
    commands_.execute(cmd::kViewCyclePerfOverlay);
  } else if (ImGui::IsKeyPressed(ImGuiKey_F4)) {
    commands_.execute(cmd::kViewToggleTimelineModes);
  } else if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_K)) {
    if (!timelineState_.selectedKeys.empty()) {
      timelineState_.graphEditor.openVelocityModal = true;
    }
  } else if (ImGui::IsKeyPressed(ImGuiKey_F9)) {
    if (io.KeyCtrl && io.KeyShift) {
      commands_.execute(cmd::kTimelineEasyEaseOut);
    } else if (io.KeyShift) {
      commands_.execute(cmd::kTimelineEasyEaseIn);
    } else if (!io.KeyCtrl && !io.KeyAlt) {
      commands_.execute(cmd::kTimelineEasyEase);
    }
  } else if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
    commands_.execute(cmd::kTimelineTogglePlay);
  } else if (!io.KeyCtrl && !io.KeySuper) {
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_PageUp)) {
      commands_.execute(io.KeyShift ? cmd::kTimelineStepPrev10Frames : cmd::kTimelineStepPrevFrame);
    } else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_PageDown)) {
      commands_.execute(io.KeyShift ? cmd::kTimelineStepNext10Frames : cmd::kTimelineStepNextFrame);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_J)) {
      commands_.execute(cmd::kTimelineJumpPrevKey);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_K)) {
      commands_.execute(cmd::kTimelineJumpNextKey);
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
      commands_.execute(cmd::kTimelineSetWorkAreaStart);
    } else if (!io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_N)) {
      commands_.execute(cmd::kTimelineSetWorkAreaEnd);
    } else if (!io.KeyAlt && (ImGui::IsKeyPressed(ImGuiKey_M) || ImGui::IsKeyPressed(ImGuiKey_KeypadMultiply))) {
      commands_.execute(cmd::kTimelineAddMarker);
    } else if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) {
      commands_.execute(io.KeyAlt ? cmd::kTimelineTrimIn : cmd::kTimelineAlignIn);
    } else if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) {
      commands_.execute(io.KeyAlt ? cmd::kTimelineTrimOut : cmd::kTimelineAlignOut);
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
  ImGuiSystemClipboard sys(imguiInitialized_);
  const double now = imguiInitialized_ ? ImGui::GetTime() : 0.0;
  return clipboard_.hasHierarchyClipboard(imguiInitialized_ ? &sys : nullptr, now, forceRefresh);
}

void EditorApp::clearTimelineSelection() {
  timelineState_.selectedKeys.clear();
  timelineState_.selTrackIdx = -1;
  timelineState_.selKeyIdx = -1;
  timelineState_.dragKind = TimelinePanelState::DragKind::None;
}

void EditorApp::actionUndo() {
  const auto res = document_.undo();
  if (res.applied) {
    if (res.assetsChanged) {
      renderer_.invalidateLocalAssets();
    }
    clampSelectionToProject();
    clearTimelineSelection();
    updateWindowTitle();
    statusBanner_ = "Undo";
  }
}

void EditorApp::actionRedo() {
  const auto res = document_.redo();
  if (res.applied) {
    if (res.assetsChanged) {
      renderer_.invalidateLocalAssets();
    }
    clampSelectionToProject();
    clearTimelineSelection();
    updateWindowTitle();
    statusBanner_ = "Redo";
  }
}

void EditorApp::actionCopySelection() {
  ImGuiSystemClipboard sys(imguiInitialized_);
  applyEditResult(iota::editor_core::edits::copySelection(
      project_, hierarchyState_, clipboard_, imguiInitialized_ ? &sys : nullptr));
}

void EditorApp::actionCutSelection() {
  ImGuiSystemClipboard sys(imguiInitialized_);
  applyEditResult(iota::editor_core::edits::cutSelection(
      project_, hierarchyState_, clipboard_, imguiInitialized_ ? &sys : nullptr));
}

void EditorApp::actionPasteClipboard() {
  ImGuiSystemClipboard sys(imguiInitialized_);
  applyEditResult(iota::editor_core::edits::pasteHierarchyClipboard(
      project_, hierarchyState_, clipboard_, imguiInitialized_ ? &sys : nullptr));
}

void EditorApp::actionDuplicateSelection() {
  applyEditResult(iota::editor_core::edits::duplicateSelection(project_, hierarchyState_));
}

void EditorApp::actionDeleteSelection() {
  applyEditResult(iota::editor_core::edits::deleteSelection(project_, hierarchyState_));
}

void EditorApp::actionPrecomposeSelection() {
  applyEditResult(iota::editor_core::edits::precomposeSelection(project_, hierarchyState_));
}

void EditorApp::actionNudgeSelection(int delta, bool toBoundary) {
  applyEditResult(iota::editor_core::edits::nudgeSelection(project_, hierarchyState_, delta, toBoundary));
}

void EditorApp::actionSplitSelectedLayers() {
  applyEditResult(iota::editor_core::edits::splitSelectedLayers(
      project_, hierarchyState_, timelineState_.activeCompIdx, audio_.currentTimeSeconds()));
}

void EditorApp::actionCopyTimelineKeyframes() {
  applyEditResult(iota::editor_core::edits::copyKeyframes(project_, timelineState_, clipboard_));
}

void EditorApp::actionPasteTimelineKeyframes() {
  int dstComp = -1;
  int dstElem = -1;
  const auto res = iota::editor_core::edits::pasteKeyframes(
      project_,
      hierarchyState_,
      timelineState_,
      clipboard_,
      timelineState_.activeCompIdx,
      audio_.currentTimeSeconds(),
      currentTargetFps(),
      &dstComp,
      &dstElem);
  if (res.mutated && dstComp >= 0) {
    timelineState_.layerReveal[makeTimelineOwnerKey(dstComp, dstElem)].expanded = true;
  }
  applyEditResult(res);
}

void EditorApp::actionDeleteTimelineKeyframes() {
  applyEditResult(iota::editor_core::edits::deleteKeyframes(project_, timelineState_));
}

void EditorApp::actionApplyEasyEase(iota::model::KeyframeEasing easing) {
  const auto res = iota::editor_core::edits::applyEasyEase(project_, timelineState_, easing);
  if (res.mutated && timelineState_.graphEditor.autoFitY) {
    timelineState_.graphEditor.fitYRequested = true;
  }
  applyEditResult(res);
}

void EditorApp::actionJumpToAdjacentKeyframe(bool next) {
  if (const auto target = iota::editor_core::edits::findAdjacentKeyframeGlobalTime(
          project_,
          hierarchyState_,
          timelineState_.activeCompIdx,
          audio_.currentTimeSeconds(),
          currentTargetFps(),
          next)) {
    transport_.seekSeconds(audio_, *target);
    renderer_.resetSimulation();
  }
}

void EditorApp::actionStepFrames(int deltaFrames) {
  transport_.stepFrames(audio_, deltaFrames, currentTargetFps());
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
  applyEditResult(iota::editor_core::edits::trimOrAlignSelectedLayers(
      project_,
      hierarchyState_,
      timelineState_.activeCompIdx,
      audio_.currentTimeSeconds(),
      isOut,
      alignInsteadOfTrim));
}

void EditorApp::pushUndoState(std::string label) {
  document_.commitSnapshot(std::move(label));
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
