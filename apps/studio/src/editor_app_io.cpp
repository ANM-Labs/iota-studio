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

#include "platform_desktop.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/preset_io/preset_io.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace iota::studio {
void EditorApp::updateWindowTitle() {
  if (isSmokeTest_ || !window_) {
    return;
  }
  const std::string rawName = project_.metadata.name.empty() ? "Untitled Project" : project_.metadata.name;
  std::string title = "Iota Studio - " + iota::core::sanitizeUtf8(rawName);
#ifdef IOTA_ENABLE_MCP
  if (mcpBridgeHost_.isListening()) {
    title += " [MCP Live]";
  }
#endif
  if (projectDirty_) {
    title += " *";
  }
  glfwSetWindowTitle(window_, title.c_str());
}

void EditorApp::applyProjectMetadata(const iota::model::ProjectMetadata& meta) {
  previewWidth_ = std::max(64, meta.previewWidth);
  previewHeight_ = std::max(64, meta.previewHeight);
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  exportCfg_.width = previewWidth_;
  exportCfg_.height = previewHeight_;
  exportCfg_.fps = std::clamp(meta.targetFps, 15, 240);
#else
  targetFpsSetting_ = std::clamp(meta.targetFps, 15, 240);
#endif
}

void EditorApp::recordProjectInLibrary(const std::filesystem::path& path) {
  if (isSmokeTest_ || path.empty()) {
    return;
  }
  iota::preset_io::RecentProjectEntry entry;
  entry.name = project_.metadata.name.empty()
                   ? iota::core::pathStemUtf8(path)
                   : iota::core::sanitizeUtf8(project_.metadata.name);
  entry.path = iota::core::pathToUtf8(path);
  entry.compositionCount = static_cast<int>(project_.compositions.size());
  entry.assetCount = static_cast<int>(project_.localAssets.size());
  projectLibrary_.recordOpened(std::move(entry));
  projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
  platform::syncPersistentStorage();
}

void EditorApp::loadBundledTemplateCatalog() {
  const std::filesystem::path dir = platform::findBundledAssetPath("assets/templates");
  if (dir.empty()) {
    bundledTemplates_.clear();
    return;
  }
#ifdef __EMSCRIPTEN__
  constexpr bool kRequireArchiveExists = false;
#else
  constexpr bool kRequireArchiveExists = true;
#endif
  bundledTemplates_ = iota::preset_io::loadBundledTemplateManifest(dir, kRequireArchiveExists);
}

void EditorApp::applyCreatedTemplateProject(iota::model::Project proj, bool promptSaveAsIota) {
#ifdef IOTA_ENABLE_MCP
  if (mcpBridgeHost_.isListening()) {
    disableMcpLiveBridge("MCP Live Bridge disabled for newly created project");
  }
#endif
  project_ = std::move(proj);
  currentProjectPath_.clear();
  renderer_.setProjectBasePath({});
  projectDirty_ = false;
  applyProjectMetadata(project_.metadata);
  setSingleSelection(0, project_.compositions.empty() || project_.compositions[0].elements.empty() ? -1 : 0);
  shaderEditor_.clearIfMissing(project_);
  renderer_.invalidateLocalAssets();
  renderer_.resetSimulation();
  undoStack_.clear(project_);
  updateWindowTitle();
  statusBanner_ = "Created project " + project_.metadata.name;
  if (promptSaveAsIota) {
    saveProjectAsDialog("iota");
  }
}

void EditorApp::openBundledTemplate(const iota::preset_io::BundledTemplateInfo& tpl,
                                    std::string nameOverride,
                                    int widthOverride,
                                    int heightOverride,
                                    int fpsOverride,
                                    std::string notesOverride,
                                    bool promptSaveAsIota) {
#ifdef __EMSCRIPTEN__
  statusBanner_ = "Loading template " + tpl.title + "...";
  platform::requestFetchBundledTemplate(
      tpl.file,
      [this,
       tpl,
       nameOverride = std::move(nameOverride),
       widthOverride,
       heightOverride,
       fpsOverride,
       notesOverride = std::move(notesOverride),
       promptSaveAsIota](std::vector<uint8_t> bytes) mutable {
        std::string err;
        auto loaded = iota::preset_io::loadProjectFromBundledTemplateMemory(
            bytes, tpl, std::move(nameOverride), widthOverride, heightOverride, fpsOverride, &err);
        if (!loaded) {
          statusBanner_ = "Failed to load template: " + err;
          return;
        }
        if (!notesOverride.empty()) {
          loaded->metadata.notes = std::move(notesOverride);
        }
        applyCreatedTemplateProject(std::move(*loaded), promptSaveAsIota);
      },
      [this](std::string err) { statusBanner_ = "Failed to load template: " + err; });
#else
  std::string err;
  auto loaded = iota::preset_io::loadProjectFromBundledTemplate(
      tpl, std::move(nameOverride), widthOverride, heightOverride, fpsOverride, &err);
  if (!loaded) {
    statusBanner_ = "Failed to load template: " + err;
    return;
  }
  if (!notesOverride.empty()) {
    loaded->metadata.notes = std::move(notesOverride);
  }
  applyCreatedTemplateProject(std::move(*loaded), promptSaveAsIota);
#endif
}

void EditorApp::refreshCommunityCatalog() {
  if (communityLoading_) return;
  communityLoading_ = true;
  communityError_.clear();
  communityStatus_ = "Fetching community templates...";

  const std::filesystem::path cacheDir = iota::preset_io::defaultCommunityTemplatesCacheDir();
  const std::filesystem::path cacheIndexPath = cacheDir / "index.json";
  if (communityTemplates_.empty()) {
    const auto cachedBytes = readAllBytes(cacheIndexPath);
    if (!cachedBytes.empty()) {
      std::string parseErr;
      const std::string_view sv(reinterpret_cast<const char*>(cachedBytes.data()), cachedBytes.size());
      if (auto parsed = iota::preset_io::parseCommunityCatalogJson(sv, &parseErr)) {
        communityTemplates_ = std::move(*parsed);
        communityFromCache_ = true;
      }
    }
  }

  platform::requestFetchUrl(
      iota::preset_io::kDefaultCommunityCatalogUrl,
      2u * 1024u * 1024u,
      [this, alive = asyncAlive_, cacheDir, cacheIndexPath](std::vector<uint8_t> bytes) {
        if (!alive->load(std::memory_order_acquire)) return;
        communityLoading_ = false;
        std::string parseErr;
        const std::string_view sv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        auto parsed = iota::preset_io::parseCommunityCatalogJson(sv, &parseErr);
        if (!parsed) {
          communityError_ = parseErr.empty() ? "Failed parsing community catalog." : parseErr;
          return;
        }
        communityTemplates_ = std::move(*parsed);
        communityFromCache_ = false;
        communityError_.clear();
        communityStatus_ = std::to_string(communityTemplates_.size()) + " template(s) available";

        std::error_code ec;
        std::filesystem::create_directories(cacheDir, ec);
        std::ofstream ofs(cacheIndexPath, std::ios::binary | std::ios::trunc);
        if (ofs) {
          ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
          ofs.close();
          platform::syncPersistentStorage();
        }
      },
      [this, alive = asyncAlive_](std::string err) {
        if (!alive->load(std::memory_order_acquire)) return;
        communityLoading_ = false;
        if (!communityTemplates_.empty()) {
          communityFromCache_ = true;
          communityStatus_ = std::to_string(communityTemplates_.size()) + " template(s) loaded";
          communityError_.clear();
        } else {
          communityError_ = "Catalog unavailable: " + err;
          communityStatus_.clear();
        }
      });
}

void EditorApp::openCommunityTemplate(const iota::preset_io::CommunityTemplateInfo& tpl,
                                      std::string nameOverride,
                                      std::string notesOverride,
                                      bool promptSaveAsIota) {
  if (communityDownloading_) return;
  const std::filesystem::path cacheDir = iota::preset_io::defaultCommunityTemplatesCacheDir();
  const std::string shaTag = tpl.archiveSha256.empty() ? std::string("latest") : tpl.archiveSha256.substr(0, 12);
  std::string safeId = tpl.id;
  for (char& ch : safeId) {
    if (ch == '/' || ch == '\\' || ch == '.') ch = '_';
  }
  const std::filesystem::path cachedArchivePath = cacheDir / iota::core::pathFromUtf8(safeId + "-" + shaTag + ".iota");

  if (const auto cachedBytes = readAllBytes(cachedArchivePath); !cachedBytes.empty()) {
    std::string err;
    if (auto loaded = iota::preset_io::loadProjectFromCommunityTemplateMemory(
            cachedBytes, tpl, nameOverride, 0, 0, 0, &err)) {
      if (!notesOverride.empty()) loaded->metadata.notes = notesOverride;
      applyCreatedTemplateProject(std::move(*loaded), promptSaveAsIota);
      return;
    }
  }

  communityDownloading_ = true;
  communityActiveId_ = tpl.title;
  communityError_.clear();
  statusBanner_ = "Downloading community template " + tpl.title + "...";

  platform::requestFetchUrl(
      tpl.archiveUrl,
      12u * 1024u * 1024u,
      [this,
       alive = asyncAlive_,
       tpl,
       cacheDir,
       cachedArchivePath,
       nameOverride = std::move(nameOverride),
       notesOverride = std::move(notesOverride),
       promptSaveAsIota](std::vector<uint8_t> bytes) mutable {
        if (!alive->load(std::memory_order_acquire)) return;
        communityDownloading_ = false;
        communityActiveId_.clear();

        std::string err;
        auto loaded = iota::preset_io::loadProjectFromCommunityTemplateMemory(
            bytes, tpl, std::move(nameOverride), 0, 0, 0, &err);
        if (!loaded) {
          communityError_ = "Failed to load template: " + err;
          statusBanner_ = communityError_;
          return;
        }

        std::error_code ec;
        std::filesystem::create_directories(cacheDir, ec);
        std::ofstream ofs(cachedArchivePath, std::ios::binary | std::ios::trunc);
        if (ofs) {
          ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
          ofs.close();
          platform::syncPersistentStorage();
        }

        if (!notesOverride.empty()) loaded->metadata.notes = std::move(notesOverride);
        applyCreatedTemplateProject(std::move(*loaded), promptSaveAsIota);
      },
      [this, alive = asyncAlive_](std::string err) {
        if (!alive->load(std::memory_order_acquire)) return;
        communityDownloading_ = false;
        communityActiveId_.clear();
        communityError_ = "Failed to download template: " + err;
        statusBanner_ = communityError_;
      });
}

bool EditorApp::loadProjectFromPath(const std::filesystem::path& path) {
#ifdef IOTA_ENABLE_MCP
  if (mcpBridgeHost_.isListening()) {
    disableMcpLiveBridge("MCP Live Bridge disabled for newly opened project");
  }
#endif
  std::string err;
  auto loaded = iota::preset_io::loadProjectFromFile(path, &err);
  if (!loaded) {
    statusBanner_ = "Failed to load preset: " + err;
    return false;
  }
  project_ = std::move(*loaded);
  if (project_.metadata.name.empty() || project_.metadata.name == "Untitled Project") {
    project_.metadata.name = iota::core::pathStemUtf8(path);
  }
  currentProjectPath_ = path;
  renderer_.setProjectBasePath(currentProjectPath_);
  projectDirty_ = false;
  applyProjectMetadata(project_.metadata);
  setSingleSelection(0, project_.compositions.empty() || project_.compositions[0].elements.empty() ? -1 : 0);
  shaderEditor_.clearIfMissing(project_);
  renderer_.invalidateLocalAssets();
  renderer_.resetSimulation();
  undoStack_.clear(project_);

  if (!project_.metadata.audioPath.empty()) {
    if (auto resolvedAudio = iota::preset_io::resolvePortableAudioPath(project_.metadata.audioPath, path);
        resolvedAudio && audio_.loadFile(*resolvedAudio)) {
      playAccumTimeSec_ = 0.0;
      audio_.pause();
    }
  }

  recordProjectInLibrary(path);
  updateWindowTitle();
  statusBanner_ = "Loaded " + iota::core::pathFilenameUtf8(path);

  std::string ext = iota::core::pathToUtf8(path.extension());
  for (char& ch : ext) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
  }
  if (ext == ".viz" && !isSmokeTest_ && !projectLibrary_.suppressVizImportNotice()) {
    lastImportedVizName_ = iota::core::pathFilenameUtf8(path);
    vizNoticeDontShowAgain_ = false;
    openVizImportNoticeModal_ = true;
  }
  return true;
}

bool EditorApp::saveCurrentProject() {
  if (currentProjectPath_.empty()) {
    return saveProjectAsDialog("iota");
  }
  project_.metadata.previewWidth = previewWidth_;
  project_.metadata.previewHeight = previewHeight_;
  project_.metadata.targetFps = currentTargetFps();
  if (!project_.metadata.audioPath.empty()) {
    project_.metadata.audioPath =
        iota::preset_io::makePortableAudioPath(project_.metadata.audioPath, currentProjectPath_);
  }
  convertExternalVideoPathsToPortable(project_, currentProjectPath_);

  std::string err;
  if (!iota::preset_io::saveProjectAutoFormat(project_, currentProjectPath_, &err)) {
    statusBanner_ = "Save failed: " + err;
    return false;
  }
  projectDirty_ = false;
  recordProjectInLibrary(currentProjectPath_);
  platform::syncPersistentStorage();
  updateWindowTitle();
  statusBanner_ = "Saved " + iota::core::pathFilenameUtf8(currentProjectPath_);
  return true;
}

bool EditorApp::saveProjectAsDialog(const char* preferredExt) {
  if (!window_) return false;
  const std::string extStr = preferredExt ? preferredExt : "iota";
  const char* title = "Save Project (.iota)";
  std::vector<platform::FileDialogFilter> filters = {
      {"Iota Project (*.iota)", "iota"},
      {"Visualizer Preset (*.viz)", "viz"},
      {"JSON Scene (*.json)", "json"},
  };
  const char* defExt = "iota";
  const char* initName = "project.iota";
  if (extStr == "viz") {
    title = "Export Preset (.viz)";
    filters = {{"Visualizer Preset (*.viz)", "viz"}};
    defExt = "viz";
    initName = "preset.viz";
  } else if (extStr == "json") {
    title = "Export Scene JSON (.json)";
    filters = {{"JSON Scene (*.json)", "json"}};
    defExt = "json";
    initName = "scene.json";
  }

#ifdef __EMSCRIPTEN__
  std::string baseName = project_.metadata.name.empty() ? "project" : project_.metadata.name;
  for (char& ch : baseName) {
    if (ch == '/' || ch == '\\' || ch == ':' || ch == '*') ch = '_';
  }
  const std::string dlName = baseName + "." + defExt;
  auto chosen = platform::showSaveFileDialog(window_, title, filters, defExt, dlName.c_str());
#else
  auto chosen = platform::showSaveFileDialog(window_, title, filters, defExt, initName);
#endif
  if (!chosen) return false;

  project_.metadata.previewWidth = previewWidth_;
  project_.metadata.previewHeight = previewHeight_;
  project_.metadata.targetFps = currentTargetFps();
  if (!project_.metadata.audioPath.empty()) {
    project_.metadata.audioPath =
        iota::preset_io::makePortableAudioPath(project_.metadata.audioPath, *chosen);
  }
  convertExternalVideoPathsToPortable(project_, *chosen);
  if (project_.metadata.name.empty() || project_.metadata.name == "Untitled Project") {
    project_.metadata.name = iota::core::pathStemUtf8(*chosen);
  }

  std::string err;
  if (!iota::preset_io::saveProjectAutoFormat(project_, *chosen, &err)) {
    statusBanner_ = "Save failed: " + err;
    return false;
  }
  currentProjectPath_ = *chosen;
  renderer_.setProjectBasePath(currentProjectPath_);
  projectDirty_ = false;
  recordProjectInLibrary(*chosen);
  platform::syncPersistentStorage();
  platform::triggerWebFileDownload(*chosen, iota::core::pathFilenameUtf8(*chosen));
  updateWindowTitle();
  statusBanner_ = "Saved " + iota::core::pathFilenameUtf8(*chosen);
  return true;
}

void EditorApp::actionOpenPreset() {
  if (!window_) return;
  runOrConfirmUnsaved("Open Project / Preset", [this]() {
    if (!window_) return;
    static constexpr platform::FileDialogFilter kFilters[] = {
        {"Iota & Presets (*.iota;*.viz;*.json;*.txt)", "iota;viz;json;txt"},
        {"All Files (*.*)", "*"},
    };
    platform::requestOpenFile(
        window_,
        "Open Project / Visualizer Preset (.iota / .viz / .json)",
        kFilters,
        [this](std::filesystem::path chosen) { loadProjectFromPath(chosen); });
  });
}

void EditorApp::actionSavePreset(bool asViz) {
  saveProjectAsDialog(asViz ? "viz" : "json");
}

void EditorApp::actionOpenAudio() {
  if (!window_) return;
  static constexpr platform::FileDialogFilter kFilters[] = {
      {"Audio Files (*.mp3;*.wav;*.flac;*.ogg;*.m4a;*.aac;*.opus)", "mp3;wav;flac;ogg;m4a;aac;opus"},
      {"All Files (*.*)", "*"},
  };
  platform::requestOpenAudioFile(
      window_,
      "Open Audio Track",
      kFilters,
      [this](std::filesystem::path chosen) {
        std::string err;
        if (audio_.loadFile(chosen, &err)) {
          const std::string pathStr = iota::core::pathToUtf8(chosen);
          const std::string fname = iota::core::pathFilenameUtf8(chosen);
          project_.metadata.audioPath = pathStr;
          project_.metadata.audioAssets[fname] = pathStr;
          playAccumTimeSec_ = 0.0;
          renderer_.resetSimulation();
          audio_.play();
          pushUndoState("Link Audio Track");
          statusBanner_ = "Playing " + fname;
        } else {
          statusBanner_ = "Audio load failed: " + err;
        }
      },
      [this](platform::DecodedAudioPayload payload) {
        loadDecodedAudioTrack(std::move(payload));
      },
      [this](std::string errMsg) {
        statusBanner_ = "Audio load failed: " + errMsg;
      });
}

bool EditorApp::loadDecodedAudioTrack(platform::DecodedAudioPayload payload) {
  iota::audio::AudioTrackData track;
  track.sampleRate = std::max(8000, payload.sampleRate);
  track.channels = 2;
  track.filePath = payload.filename;
  track.title = iota::core::pathStemUtf8(iota::core::pathFromUtf8(payload.filename));
  track.interleavedPcm = std::move(payload.interleavedPcm);
  iota::audio::rebuildMonoAndDuration(track);
  std::string err;
  if (!audio_.loadTrack(std::move(track), &err)) {
    statusBanner_ = "Audio load failed: " + err;
    return false;
  }
  project_.metadata.audioPath = payload.filename;
  project_.metadata.audioAssets[payload.filename] = payload.filename;
  playAccumTimeSec_ = 0.0;
  renderer_.resetSimulation();
  platform::resumeWebAudioContext();
  audio_.play();
  pushUndoState("Link Audio Track");
  statusBanner_ = "Playing " + payload.filename;
  return true;
}

#ifdef __EMSCRIPTEN__
void EditorApp::handleDroppedOrPickedFile(const std::filesystem::path& path) {
  std::string ext = iota::core::pathToUtf8(path.extension());
  for (char& ch : ext) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
  }
  if (ext == ".iota" || ext == ".viz" || ext == ".json" || ext == ".txt") {
    loadProjectFromPath(path);
    return;
  }
  if (ext == ".mp3" || ext == ".wav" || ext == ".flac" || ext == ".ogg" ||
      ext == ".m4a" || ext == ".aac" || ext == ".opus") {
    std::string err;
    if (audio_.loadFile(path, &err)) {
      const std::string fname = iota::core::pathFilenameUtf8(path);
      project_.metadata.audioPath = fname;
      playAccumTimeSec_ = 0.0;
      renderer_.resetSimulation();
      platform::resumeWebAudioContext();
      audio_.play();
      pushUndoState("Drop Audio Track");
      statusBanner_ = "Playing " + fname;
    } else {
      statusBanner_ = "Audio drop failed: " + err;
    }
    return;
  }
  auto bytes = readAllBytes(path);
  if (bytes.empty()) {
    statusBanner_ = "Dropped file was empty";
    return;
  }
  const std::string fname = iota::core::pathFilenameUtf8(path);
  project_.localAssets[fname] = std::move(bytes);
  renderer_.invalidateLocalAssets();
  if (ext == ".glsl" || ext == ".frag" || ext == ".vert" || ext == ".fsh" || ext == ".vsh" || ext == ".fs" || ext == ".vs") {
    pushUndoState("Drop Shader Asset");
    openShaderInEditor(fname);
    statusBanner_ = "Imported local:" + fname + " into Shader Editor";
  } else {
    assetBrowserState_.selectedKind = BrowserItemKind::LocalImage;
    assetBrowserState_.selectedLabel = fname;
    assetBrowserState_.selectedUri = "local:" + fname;
    pushUndoState("Drop Local Asset");
    statusBanner_ = "Imported asset local:" + fname;
  }
}
#endif

void EditorApp::actionLoadBuiltinTestTone(float freqHz) {
  auto track = iota::audio::createSyntheticSineTrack(freqHz, 8.0, 44100, 0.35f, "110 Hz Synth Test Tone");
  audio_.loadTrack(std::move(track));
  playAccumTimeSec_ = 0.0;
}

#ifdef IOTA_ENABLE_MCP

class EditorLiveStudioTarget final : public iota::mcp::IStudioBridgeTarget {
 public:
  explicit EditorLiveStudioTarget(EditorApp& app) noexcept : app_(app) {}

  bool isLiveStudio() const noexcept override { return true; }
  iota::model::Project& project() noexcept override { return app_.project_; }
  const iota::model::Project& project() const noexcept override { return app_.project_; }
  iota::audio::AudioEngine& audio() noexcept override { return app_.audio_; }
  const iota::audio::AudioEngine& audio() const noexcept override { return app_.audio_; }
  std::filesystem::path currentProjectPath() const override { return app_.currentProjectPath_; }

  bool loadProject(const std::filesystem::path& path,
                   std::string* outError,
                   std::filesystem::path* outWorkingCopyPath) override {
    std::string err;
    auto loaded = iota::preset_io::loadProjectFromFile(path, &err);
    if (!loaded) {
      if (outError) *outError = err;
      return false;
    }

    if (loaded->metadata.name.empty() || loaded->metadata.name == "Untitled Project") {
      loaded->metadata.name = iota::core::pathStemUtf8(path);
    }

    std::filesystem::path nextPath = path;
    std::filesystem::path origPath;
    if (!iota::mcp::isMcpWorkingCopyPath(path)) {
      const auto copyPath = iota::mcp::computeMcpWorkingCopyPath(path);
      if (!iota::preset_io::saveProjectAutoFormat(*loaded, copyPath, &err)) {
        if (outError) *outError = "Failed to create MCP working copy: " + err;
        return false;
      }
      origPath = path;
      nextPath = copyPath;
    }

    app_.project_ = std::move(*loaded);
    app_.mcpOriginalProjectPath_ = std::move(origPath);
    app_.currentProjectPath_ = nextPath;
    app_.renderer_.setProjectBasePath(nextPath);
    app_.projectDirty_ = false;
    app_.applyProjectMetadata(app_.project_.metadata);
    app_.setSingleSelection(
        0, app_.project_.compositions.empty() || app_.project_.compositions[0].elements.empty() ? -1 : 0);
    app_.renderer_.invalidateLocalAssets();
    app_.renderer_.resetSimulation();
    app_.undoStack_.clear(app_.project_);

    if (!app_.project_.metadata.audioPath.empty()) {
      if (auto resolvedAudio = iota::preset_io::resolvePortableAudioPath(app_.project_.metadata.audioPath, path);
          resolvedAudio && app_.audio_.loadFile(*resolvedAudio)) {
        app_.playAccumTimeSec_ = 0.0;
        app_.audio_.pause();
      }
    }

    app_.recordProjectInLibrary(nextPath);
    app_.updateWindowTitle();
    app_.statusBanner_ = "MCP Opened Working Copy: " + iota::core::pathFilenameUtf8(nextPath);
    if (outWorkingCopyPath) {
      *outWorkingCopyPath = nextPath;
    }
    return true;
  }

  bool createNewProject(iota::model::Project project,
                        const std::string& undoLabel) override {
    app_.project_ = std::move(project);
    app_.currentProjectPath_.clear();
    app_.renderer_.setProjectBasePath({});
    app_.mcpOriginalProjectPath_.clear();
    app_.projectDirty_ = true;
    app_.applyProjectMetadata(app_.project_.metadata);
    app_.setSingleSelection(
        0, app_.project_.compositions.empty() || app_.project_.compositions[0].elements.empty() ? -1 : 0);
    app_.renderer_.invalidateLocalAssets();
    app_.renderer_.resetSimulation();
    app_.pushUndoState(undoLabel);
    app_.updateWindowTitle();
    app_.statusBanner_ = undoLabel;
    return true;
  }

  bool saveProject(const std::filesystem::path& path,
                   bool allowVizOverwrite,
                   std::string* outError,
                   std::filesystem::path* outSavedPath) override {
    const std::filesystem::path target = path.empty() ? app_.currentProjectPath_ : path;
    if (target.empty()) {
      if (outError) *outError = "No target path provided and current project has not been saved yet.";
      return false;
    }
    if (iota::mcp::isVizExtension(target) && !allowVizOverwrite && iota::core::pathExistsNoThrow(target)) {
      if (outError) {
        *outError =
            "Refusing to overwrite legacy .viz template '" + iota::core::pathToUtf8(target) +
            "' without allow_viz_overwrite=true. Save to a .iota path instead.";
      }
      return false;
    }

    app_.project_.metadata.previewWidth = app_.previewWidth_;
    app_.project_.metadata.previewHeight = app_.previewHeight_;
    app_.project_.metadata.targetFps = std::clamp(app_.exportCfg_.fps, 15, 120);

    std::string err;
    if (!iota::preset_io::saveProjectAutoFormat(app_.project_, target, &err)) {
      if (outError) *outError = err;
      return false;
    }
    app_.currentProjectPath_ = target;
    app_.renderer_.setProjectBasePath(target);
    app_.projectDirty_ = false;
    app_.recordProjectInLibrary(target);
    app_.updateWindowTitle();
    app_.statusBanner_ = "MCP Saved " + iota::core::pathFilenameUtf8(target);
    if (outSavedPath) {
      *outSavedPath = target;
    }
    return true;
  }

  void commitEdit(const std::string& label,
                  bool invalidateAssets,
                  bool resetSim) override {
    app_.clampSelectionToProject();
    if (invalidateAssets) {
      app_.renderer_.invalidateLocalAssets();
    }
    if (resetSim) {
      app_.renderer_.resetSimulation();
    }
    app_.pushUndoState(label.empty() ? "MCP Edit" : label);
    app_.statusBanner_ = label.empty() ? "MCP Edit" : label;
  }

  bool canUndo() const noexcept override { return app_.undoStack_.canUndo(); }
  bool canRedo() const noexcept override { return app_.undoStack_.canRedo(); }

  bool undo(std::string* outLabel) override {
    if (!app_.undoStack_.canUndo()) {
      return false;
    }
    const std::string desc = app_.undoStack_.undoDescription();
    app_.actionUndo();
    if (outLabel) *outLabel = desc;
    return true;
  }

  bool redo(std::string* outLabel) override {
    if (!app_.undoStack_.canRedo()) {
      return false;
    }
    const std::string desc = app_.undoStack_.redoDescription();
    app_.actionRedo();
    if (outLabel) *outLabel = desc;
    return true;
  }

  bool renderPreviewPng(int width,
                        int height,
                        double timeSec,
                        int preRollFrames,
                        bool fxaa,
                        std::vector<uint8_t>& outPng,
                        iota::engine::RenderFrameStats& outStats,
                        std::string* outError,
                        std::string targetCompositionId = {}) override {
    const int w = std::clamp(width > 0 ? width : app_.previewWidth_, 64, 4096);
    const int h = std::clamp(height > 0 ? height : app_.previewHeight_, 64, 4096);
    const int roll = std::clamp(preRollFrames, 0, 120);
    const double tTarget = std::max(0.0, timeSec);
    const float dt = 1.0f / static_cast<float>(std::clamp(app_.exportCfg_.fps, 15, 120));

    app_.renderer_.resetSimulation();
    iota::rhi::RenderTargetHandle finalRt{};
    for (int i = -roll; i <= 0; ++i) {
      const double tFrame = std::max(0.0, tTarget + static_cast<double>(i) * dt);
      iota::engine::FrameTiming timing;
      timing.dt = dt;
      timing.totalTimeSec = tFrame;
      timing.playAccumTimeSec = tFrame;
      timing.isExporting = true;
      timing.visOffsetMs = app_.visOffsetMs_;
      timing.fxaaEnabled = fxaa;
      timing.fpsStat = static_cast<float>(std::clamp(app_.exportCfg_.fps, 15, 120));
      timing.targetCompositionId = targetCompositionId;

      finalRt = app_.renderer_.renderFrame(app_.project_, app_.audio_, timing, w, h, {}, &outStats);
      if (!finalRt) {
        if (outError) *outError = "SceneRenderer returned null render target.";
        return false;
      }
    }

    std::vector<uint8_t> rgba;
    int rw = 0;
    int rh = 0;
    if (!app_.device_->readRenderTargetRgba(finalRt, rw, rh, rgba, true) || rw != w || rh != h) {
      if (outError) *outError = "Failed to read rendered preview framebuffer.";
      return false;
    }

    outPng = iota::mcp::encodeRgbaToPng(rw, rh, rgba);
    if (outPng.empty()) {
      if (outError) *outError = "PNG compression failed.";
      return false;
    }
    return true;
  }

  bool exportVideo(const iota::export_video::ExportSettings& settings,
                   std::string* outError,
                   std::string* outEncoderUsed,
                   bool* outUsedFallback,
                   std::string* outFallbackNotice) override {
    iota::export_video::ExportSettings effective = settings;
    effective.visOffsetMs = app_.visOffsetMs_;
    iota::export_video::VideoExportSession session;
    if (!session.begin(effective, app_.audio_, outError)) {
      return false;
    }
    if (outEncoderUsed) *outEncoderUsed = session.activeEncoderDisplayName();
    if (outUsedFallback) *outUsedFallback = session.usedCpuFallback();
    if (outFallbackNotice) *outFallbackNotice = session.fallbackNotice();

    app_.renderer_.resetSimulation();
    while (!session.isDone()) {
      if (!session.stepFrame(*app_.device_, app_.renderer_, app_.project_, app_.audio_, outError)) {
        session.cancel();
        return false;
      }
    }
    const bool fin = session.finish(outError);
    app_.renderer_.resetSimulation();
    return fin;
  }

  bool controlPlayback(std::string_view action,
                       std::optional<double> seekSec,
                       std::string* outError) override {
    if (seekSec.has_value()) {
      const double clamped = std::max(0.0, *seekSec);
      app_.audio_.seekSeconds(clamped);
      app_.playAccumTimeSec_ = clamped;
    }
    if (action == "play") {
      app_.audio_.play();
    } else if (action == "pause") {
      app_.audio_.pause();
    } else if (action == "stop") {
      app_.audio_.stop();
      app_.playAccumTimeSec_ = 0.0;
    } else if (action == "toggle") {
      if (app_.audio_.isPlaying()) app_.audio_.pause();
      else app_.audio_.play();
    } else if (action == "seek") {
      if (!seekSec.has_value()) {
        if (outError) *outError = "Action 'seek' requires seek_sec.";
        return false;
      }
    } else if (!action.empty()) {
      if (outError) *outError = "Unknown playback action: " + std::string(action);
      return false;
    }
    return true;
  }

  int previewWidth() const noexcept override { return app_.previewWidth_; }
  int previewHeight() const noexcept override { return app_.previewHeight_; }
  int targetFps() const noexcept override { return std::clamp(app_.exportCfg_.fps, 15, 120); }

  void setPreviewMetrics(int width, int height, int fps) override {
    if (width > 0) {
      app_.previewWidth_ = std::clamp(width, 64, 4096);
      app_.project_.metadata.previewWidth = app_.previewWidth_;
    }
    if (height > 0) {
      app_.previewHeight_ = std::clamp(height, 64, 4096);
      app_.project_.metadata.previewHeight = app_.previewHeight_;
    }
    if (fps > 0) {
      app_.exportCfg_.fps = std::clamp(fps, 15, 120);
      app_.project_.metadata.targetFps = app_.exportCfg_.fps;
    }
  }

 private:
  EditorApp& app_;
};

bool EditorApp::enableMcpLiveBridge() {
  if (mcpBridgeHost_.isListening()) {
    return true;
  }

  if (!currentProjectPath_.empty() && !iota::mcp::isMcpWorkingCopyPath(currentProjectPath_)) {
    const std::filesystem::path copyPath = iota::mcp::computeMcpWorkingCopyPath(currentProjectPath_);
    project_.metadata.previewWidth = previewWidth_;
    project_.metadata.previewHeight = previewHeight_;
    project_.metadata.targetFps = std::clamp(exportCfg_.fps, 15, 120);

    std::string saveErr;
    if (!iota::preset_io::saveProjectAutoFormat(project_, copyPath, &saveErr)) {
      statusBanner_ = "Failed to create MCP working copy: " + saveErr;
      return false;
    }
    mcpOriginalProjectPath_ = currentProjectPath_;
    currentProjectPath_ = copyPath;
    renderer_.setProjectBasePath(currentProjectPath_);
    projectDirty_ = false;
    recordProjectInLibrary(copyPath);
  }

  pushUndoState("Before MCP Live Bridge");

  if (!mcpBridgeHost_.start()) {
    statusBanner_ = "Failed to start MCP Live Bridge listener.";
    return false;
  }

  updateWindowTitle();
  if (!currentProjectPath_.empty()) {
    statusBanner_ = "MCP Live Bridge enabled (" + iota::core::pathFilenameUtf8(currentProjectPath_) + ")";
  } else {
    statusBanner_ = "MCP Live Bridge enabled";
  }
  return true;
}

void EditorApp::disableMcpLiveBridge(std::string_view reason) {
  mcpBridgeHost_.stop();
  mcpOriginalProjectPath_.clear();
  updateWindowTitle();
  if (!reason.empty()) {
    statusBanner_ = std::string(reason);
  }
}

void EditorApp::pollMcpLiveBridge() {
  if (!mcpBridgeHost_.isListening()) {
    return;
  }
  EditorLiveStudioTarget target(*this);
  const uint64_t handled = mcpBridgeHost_.requestsHandled();
  mcpBridgeHost_.pollAndDispatch(
      [&](const nlohmann::json& req) {
        return iota::mcp::executeTargetBridgeRequest(target, req, handled);
      },
      8);
}

#endif  // IOTA_ENABLE_MCP

std::string EditorApp::activeCompositionDisplayName() const {
  if (project_.compositions.empty()) {
    return {};
  }
  int idx = selectedCompIdx_;
  if (idx < 0 || idx >= static_cast<int>(project_.compositions.size())) {
    idx = 0;
  }
  return project_.compositions[static_cast<size_t>(idx)].displayName;
}

void EditorApp::persistDiscordSettings() {
  if (!isSmokeTest_) {
    projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
  }
}

void EditorApp::updateDiscordPresence(double nowWallSec, bool isMinimized) {
  if (isSmokeTest_) {
    return;
  }
  constexpr double kIdleTimeoutSec = 60.0;
  iota::discord::PresenceSnapshot snapshot;
  snapshot.compositionName = activeCompositionDisplayName();

#ifdef IOTA_ENABLE_VIDEO_EXPORT
  if (exportSession_.isActive()) {
    snapshot.state = iota::discord::PresenceActivityState::Exporting;
    snapshot.exportEncodedFrames = exportSession_.encodedFrames();
    snapshot.exportTotalFrames = exportSession_.totalFrames();
  } else
#endif
  if (audio_.isPlaying()) {
    snapshot.state = iota::discord::PresenceActivityState::Previewing;
  } else if (isMinimized || (nowWallSec - lastUserActivityWallSec_ >= kIdleTimeoutSec)) {
    snapshot.state = iota::discord::PresenceActivityState::Idle;
  } else {
    snapshot.state = iota::discord::PresenceActivityState::Editing;
  }

  discordPresence_.updateState(snapshot);
  discordPresence_.tick(nowWallSec);
}


}  // namespace iota::studio
