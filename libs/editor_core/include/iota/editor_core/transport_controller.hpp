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

#include "iota/audio/audio_engine.hpp"
#include "iota/model/scene.hpp"

#include <cstdint>
#include <string>

namespace iota::editor_core {

enum class TimecodeFormat : uint8_t {
  Smpte = 0,
  Seconds = 1,
  Frames = 2,
};

/// UI-independent playback clock, frame stepping, work-area looping, and timecode formatting.
class TransportController {
 public:
  void advanceFrame(float dt, bool isPlaying) noexcept;
  void resetPlayAccum(double sec = 0.0) noexcept;

  [[nodiscard]] double totalTimeSec() const noexcept { return totalTimeSec_; }
  [[nodiscard]] double playAccumTimeSec() const noexcept { return playAccumTimeSec_; }

  void togglePlayPause(iota::audio::AudioEngine& audio);
  double seekSeconds(iota::audio::AudioEngine& audio, double targetSec);
  double stepFrames(iota::audio::AudioEngine& audio, int deltaFrames, int targetFps);

  /// Enforces AE-style work-area looping during playback. Returns true when it jumped back to workAreaStartSec.
  bool enforceWorkAreaLoop(iota::audio::AudioEngine& audio, const iota::model::ProjectMetadata& meta);

  [[nodiscard]] static std::string formatTimecode(double sec, int fps, TimecodeFormat fmt);

 private:
  double totalTimeSec_ = 0.0;
  double playAccumTimeSec_ = 0.0;
};

}  // namespace iota::editor_core
