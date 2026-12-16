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

#include "iota/model/property.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace iota::model {

/// Single word or syllable span inside an Enhanced LRC (ELRC) line (`<mm:ss.xx>word`).
struct LyricWord {
  double startSec = 0.0;
  double endSec = 0.0;
  std::string text;
};

/// Single timestamped lyric cue (with optional paired translation/romanization and ELRC words).
struct LyricLine {
  double startSec = 0.0;
  double endSec = 0.0;
  std::string text;
  std::string secondaryText;
  std::vector<LyricWord> words;
};

/// Parsed `.lrc` / Enhanced `.lrc` document sorted chronologically.
struct LrcDocument {
  std::string title;
  std::string artist;
  std::string album;
  std::string author;
  double offsetMs = 0.0;  // From `[offset:+/-ms]` tag (positive shifts lyrics earlier per LRC spec)
  std::vector<LyricLine> lines;

  [[nodiscard]] bool empty() const noexcept { return lines.empty(); }
};

/// Parses standard `.lrc`, Enhanced `.lrc` (ELRC `<mm:ss.xx>` word tags), and Lyricsfile YAML
/// (`.lyricsfile.yaml` v1.0) UTF-8 text automatically.
/// Handles UTF-8 BOM, CRLF/LF, repeated multi-timestamps (`[00:12.00][01:05.00]`),
/// `[offset:]` / `offset_ms` metadata, dual-line translations (identical timestamps), and
/// instrumental gap clamping.
[[nodiscard]] LrcDocument parseLrc(std::string_view input, double maxLineHoldSec = 8.0);

/// Parses a Lyricsfile YAML (`.lyricsfile.yaml` v1.0) document explicitly.
[[nodiscard]] LrcDocument parseLyricsFileYaml(std::string_view input, double maxLineHoldSec = 8.0);

/// Returns the index of the active lyric line at `timeSec` (`startSec <= timeSec < endSec`),
/// or `-1` if `timeSec` is before the first line or inside an instrumental gap.
[[nodiscard]] int findActiveLyricLineIndex(const LrcDocument& doc, double timeSec) noexcept;

/// Returns the index of the most recent line with `startSec <= timeSec` (even during an instrumental
/// gap), or `-1` if `timeSec` is before the first line. Useful for smooth vertical scroll stacks.
[[nodiscard]] int findLatestLyricLineIndex(const LrcDocument& doc, double timeSec) noexcept;

/// Evaluates normalized progress `[0.0 .. 1.0]` across `line` at `timeSec`.
/// When Enhanced LRC `words` are present, interpolates accurately across word timestamps;
/// otherwise interpolates linearly across `[line.startSec, line.endSec]`.
[[nodiscard]] double evaluateLyricLineProgress(const LyricLine& line, double timeSec) noexcept;

/// Applies one of the built-in Lyrics animation/layout presets to a `Lyrics` element's PropertyBag:
/// `CinemaFade`, `AppleMusicFlow`, `KaraokeSweep`, `KineticSlide`, `BlurDissolve`,
/// `Typewriter`, `WordPopBeat`, `GlitchSnap`.
void applyLyricPreset(PropertyBag& props, std::string_view presetName);

}  // namespace iota::model
