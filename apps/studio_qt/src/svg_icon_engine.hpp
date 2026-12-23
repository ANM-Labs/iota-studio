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

#include <QIcon>
#include <QIconEngine>
#include <cstdint>

namespace iota::studio_qt {

class ThemeManager;

enum class IconId : uint8_t {
  New,
  Open,
  Save,
  Undo,
  Redo,
  Play,
  Pause,
  Stop,
  StepBack,
  StepForward,
  Lock,
  Unlock,
  ResetSim,
  Viewport,
  Theme,
  Layout,
};

/// Custom QIconEngine that renders inline monochrome SVGs tinted dynamically
/// to the active ThemeManager EditorSurfaceTokens at full device pixel ratio.
class SvgIconEngine final : public QIconEngine {
 public:
  SvgIconEngine(const ThemeManager* theme, IconId id);

  void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override;
  QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override;
  QIconEngine* clone() const override;

 private:
  const ThemeManager* theme_ = nullptr;
  IconId id_;
};

[[nodiscard]] QIcon makeTintedIcon(const ThemeManager& theme, IconId id);

}  // namespace iota::studio_qt
