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

#pragma once

#include "iota/model/scene.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace iota::script {

struct ScriptLogEntry {
  enum class Level {
    Info,
    Warn,
    Error,
  };
  Level level = Level::Info;
  std::string text;
};

struct ScriptContext {
  iota::model::Project* project = nullptr;
  int activeCompIndex = 0;
  int selectedElemIndex = -1;
  double playheadTimeSec = 0.0;
  double audioDurationSec = 0.0;
  int audioSampleRate = 44100;
  int audioChannels = 2;
  std::string audioTitle;
  size_t maxInstructions = 1'000'000;
};

struct ScriptRunResult {
  bool ok = false;
  bool mutated = false;
  std::string error;
  std::vector<ScriptLogEntry> logs;
  double elapsedMs = 0.0;
};

struct StarterScript {
  std::string filename;
  std::string title;
  std::string description;
  std::string code;
};

/// Executes a sandboxed Lua 5.4 script against the live Project in `ctx`.
/// On error, restores the pre-run project snapshot so partial mutations never leak.
ScriptRunResult runScript(std::string_view code,
                          ScriptContext& ctx,
                          std::string_view chunkName = "script.lua");

/// Returns the 6 built-in starter automation scripts.
const std::vector<StarterScript>& bundledStarterScripts();

/// Writes bundled starter scripts into `dir` (creating it if needed).
/// Returns the number of files written.
int installStarterScripts(const std::filesystem::path& dir, bool overwrite = false);

struct ScriptUniformValue {
  enum class Kind : uint8_t { Float = 0, Vec2 = 1, Vec4 = 2, Int = 3 };
  Kind kind = Kind::Float;
  std::array<float, 4> f{0.0f, 0.0f, 0.0f, 0.0f};
  int i = 0;
};

struct LiveFrameContext {
  double timeSec = 0.0;
  double dtSec = 1.0 / 60.0;
  double durationSec = 0.0;
  float beat = 0.0f;
  std::array<float, 3> soundKeys{0.0f, 0.0f, 0.0f};
  std::span<const float> bars;
  double workAreaStartSec = 0.0;
  double workAreaEndSec = 0.0;
  const std::vector<iota::model::TimelineMarker>* markers = nullptr;
  std::string trackTitle;
  std::string trackArtist;
  std::string trackAlbum;
  std::string activeLyric;
  std::string nextLyric;
  double lyricProgress = 0.0;
  bool isPlaying = false;
  bool isExporting = false;
  size_t maxInstructions = 200'000;
};

/// Persistent sandboxed Lua 5.4 runtime that evaluates `on_frame(ctx)` once per frame
/// and collects custom uniforms (`shader.setFloat/Vec2/Vec4/Int`) and per-layer text
/// overrides (`text.set(layerName, str)`) for live preview and offline export.
class LiveScriptRuntime {
 public:
  LiveScriptRuntime();
  ~LiveScriptRuntime();

  LiveScriptRuntime(const LiveScriptRuntime&) = delete;
  LiveScriptRuntime& operator=(const LiveScriptRuntime&) = delete;

  bool evaluateFrame(std::string_view code, const LiveFrameContext& ctx);
  void clear();

  [[nodiscard]] const std::unordered_map<std::string, ScriptUniformValue>& uniforms() const noexcept;
  [[nodiscard]] const std::unordered_map<std::string, std::string>& textOverrides() const noexcept;
  [[nodiscard]] const std::string& lastError() const noexcept;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

std::string_view defaultLiveScriptTemplate();

}  // namespace iota::script
