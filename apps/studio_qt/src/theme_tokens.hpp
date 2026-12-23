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

#include <QColor>
#include <cstdint>

namespace iota::studio_qt {

enum class ColorSchemeMode : uint8_t {
  FollowSystem = 0,
  IotaDark = 1,
  IotaLight = 2,
};

enum class WidgetStyleMode : uint8_t {
  System = 0,
  Fusion = 1,
};

/// Centralized design tokens for custom QPainter-rendered editor surfaces
/// (Timeline, Graph Editor, SoundKeys, Viewport overlays, ScrubSpinBox).
/// Independent of third-party QStyle internals and brittle QSS rules.
struct EditorSurfaceTokens {
  bool isDark = true;

  QColor canvasBg;
  QColor panelBg;
  QColor panelElevatedBg;
  QColor headerBg;
  QColor rulerBg;
  QColor trackRowBg;
  QColor trackRowAltBg;

  QColor borderSubtle;
  QColor borderStrong;

  QColor textPrimary;
  QColor textSecondary;
  QColor textMuted;

  QColor accentPrimary;
  QColor accentHover;
  QColor accentMuted;

  QColor playheadColor;
  QColor workAreaFill;
  QColor workAreaBorder;
  QColor keyframeColor;
  QColor keyframeSelectedColor;
  QColor markerColor;

  QColor waveformFill;
  QColor waveformStroke;

  QColor soundKeysR1;
  QColor soundKeysR2;
  QColor soundKeysR3;

  QColor success;
  QColor warning;
  QColor danger;

  int radiusSm = 3;
  int radiusMd = 6;
  int spacingSm = 4;
  int spacingMd = 8;
  int rowHeight = 26;
};

[[nodiscard]] inline EditorSurfaceTokens makeDarkSurfaceTokens() {
  EditorSurfaceTokens t;
  t.isDark = true;
  t.canvasBg = QColor(14, 15, 19);
  t.panelBg = QColor(24, 26, 32);
  t.panelElevatedBg = QColor(32, 35, 43);
  t.headerBg = QColor(28, 30, 38);
  t.rulerBg = QColor(20, 22, 28);
  t.trackRowBg = QColor(26, 28, 35);
  t.trackRowAltBg = QColor(30, 33, 41);

  t.borderSubtle = QColor(48, 52, 64);
  t.borderStrong = QColor(72, 78, 96);

  t.textPrimary = QColor(232, 236, 244);
  t.textSecondary = QColor(178, 186, 202);
  t.textMuted = QColor(120, 128, 146);

  t.accentPrimary = QColor(64, 156, 255);
  t.accentHover = QColor(94, 174, 255);
  t.accentMuted = QColor(64, 156, 255, 56);

  t.playheadColor = QColor(255, 92, 92);
  t.workAreaFill = QColor(64, 156, 255, 34);
  t.workAreaBorder = QColor(64, 156, 255, 170);
  t.keyframeColor = QColor(196, 204, 218);
  t.keyframeSelectedColor = QColor(255, 198, 64);
  t.markerColor = QColor(88, 204, 172);

  t.waveformFill = QColor(64, 156, 255, 90);
  t.waveformStroke = QColor(102, 178, 255, 190);

  t.soundKeysR1 = QColor(255, 98, 86);
  t.soundKeysR2 = QColor(255, 196, 66);
  t.soundKeysR3 = QColor(74, 184, 255);

  t.success = QColor(74, 201, 132);
  t.warning = QColor(245, 180, 65);
  t.danger = QColor(239, 83, 80);
  return t;
}

[[nodiscard]] inline EditorSurfaceTokens makeLightSurfaceTokens() {
  EditorSurfaceTokens t;
  t.isDark = false;
  t.canvasBg = QColor(224, 228, 236);
  t.panelBg = QColor(244, 246, 250);
  t.panelElevatedBg = QColor(252, 253, 255);
  t.headerBg = QColor(234, 238, 245);
  t.rulerBg = QColor(229, 233, 241);
  t.trackRowBg = QColor(246, 248, 252);
  t.trackRowAltBg = QColor(238, 241, 247);

  t.borderSubtle = QColor(208, 214, 226);
  t.borderStrong = QColor(172, 181, 198);

  t.textPrimary = QColor(28, 33, 44);
  t.textSecondary = QColor(78, 86, 102);
  t.textMuted = QColor(126, 134, 152);

  t.accentPrimary = QColor(24, 114, 224);
  t.accentHover = QColor(16, 98, 200);
  t.accentMuted = QColor(24, 114, 224, 38);

  t.playheadColor = QColor(218, 56, 56);
  t.workAreaFill = QColor(24, 114, 224, 32);
  t.workAreaBorder = QColor(24, 114, 224, 180);
  t.keyframeColor = QColor(88, 96, 114);
  t.keyframeSelectedColor = QColor(218, 136, 12);
  t.markerColor = QColor(18, 152, 124);

  t.waveformFill = QColor(24, 114, 224, 70);
  t.waveformStroke = QColor(24, 114, 224, 185);

  t.soundKeysR1 = QColor(214, 58, 48);
  t.soundKeysR2 = QColor(206, 138, 10);
  t.soundKeysR3 = QColor(22, 120, 210);

  t.success = QColor(26, 148, 84);
  t.warning = QColor(196, 128, 16);
  t.danger = QColor(206, 48, 46);
  return t;
}

}  // namespace iota::studio_qt
