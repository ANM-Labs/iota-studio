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

#include "iota/editor_core/transport_controller.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace iota::editor_core {

void TransportController::advanceFrame(float dt, bool isPlaying) noexcept {
  totalTimeSec_ += dt;
  if (isPlaying) {
    playAccumTimeSec_ += dt;
  }
}

void TransportController::resetPlayAccum(double sec) noexcept {
  playAccumTimeSec_ = std::max(0.0, sec);
}

void TransportController::togglePlayPause(iota::audio::AudioEngine& audio) {
  if (audio.isPlaying()) {
    audio.pause();
  } else {
    audio.play();
  }
}

double TransportController::seekSeconds(iota::audio::AudioEngine& audio, double targetSec) {
  const double dur = audio.durationSeconds();
  double target = std::max(0.0, targetSec);
  if (dur > 0.0) {
    target = std::min(target, dur);
  }
  audio.seekSeconds(target);
  playAccumTimeSec_ = target;
  return target;
}

double TransportController::stepFrames(iota::audio::AudioEngine& audio,
                                       int deltaFrames,
                                       int targetFps) {
  const int fps = std::max(1, targetFps);
  const double target = audio.currentTimeSeconds() +
                        static_cast<double>(deltaFrames) / static_cast<double>(fps);
  return seekSeconds(audio, target);
}

bool TransportController::enforceWorkAreaLoop(iota::audio::AudioEngine& audio,
                                              const iota::model::ProjectMetadata& meta) {
  if (!audio.isPlaying() || !meta.workAreaLoop ||
      (meta.workAreaStartSec < 0.0 && meta.workAreaEndSec < 0.0)) {
    return false;
  }
  const double waStart = std::max(0.0, meta.workAreaStartSec);
  const double waEnd = (meta.workAreaEndSec >= 0.0)
                           ? meta.workAreaEndSec
                           : audio.durationSeconds();
  if (waEnd > waStart + 0.05 && audio.currentTimeSeconds() >= waEnd) {
    audio.seekSeconds(waStart);
    return true;
  }
  return false;
}

std::string TransportController::formatTimecode(double sec, int fps, TimecodeFormat fmt) {
  const double clamped = std::max(0.0, sec);
  const int safeFps = std::max(1, fps);
  char buf[64]{};

  switch (fmt) {
    case TimecodeFormat::Frames: {
      const long long frame = static_cast<long long>(std::llround(clamped * static_cast<double>(safeFps)));
      std::snprintf(buf, sizeof(buf), "%lldf", frame);
      return buf;
    }
    case TimecodeFormat::Seconds: {
      std::snprintf(buf, sizeof(buf), "%.2fs", clamped);
      return buf;
    }
    case TimecodeFormat::Smpte:
    default: {
      const long long totalFrames = static_cast<long long>(std::floor(clamped * static_cast<double>(safeFps) + 1e-6));
      const long long ff = totalFrames % safeFps;
      const long long totalSec = totalFrames / safeFps;
      const long long ss = totalSec % 60;
      const long long totalMin = totalSec / 60;
      const long long mm = totalMin % 60;
      const long long hh = totalMin / 60;
      if (hh > 0) {
        std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld:%02lld", hh, mm, ss, ff);
      } else {
        std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld", mm, ss, ff);
      }
      return buf;
    }
  }
}

}  // namespace iota::editor_core
