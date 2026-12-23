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

#include "theme_tokens.hpp"

#include <QWidget>

namespace iota::studio_qt {

/// Custom QPainter Phase 1 Timeline & Transport Strip painted exclusively from
/// EditorSurfaceTokens so Layer 3 of the theme architecture can be validated live
/// across native Breeze/Darkly, Iota Dark, and Iota Light.
class TimelineStripWidget : public QWidget {
  Q_OBJECT

 public:
  explicit TimelineStripWidget(QWidget* parent = nullptr);

  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void setTimeState(double currentSec,
                    double durationSec,
                    double workAreaStartSec,
                    double workAreaEndSec,
                    bool workAreaEnabled);
  void setLayerCount(int layerCount);

  [[nodiscard]] QSize sizeHint() const override { return QSize(640, 128); }
  [[nodiscard]] QSize minimumSizeHint() const override { return QSize(240, 96); }

 Q_SIGNALS:
  void seekRequested(double seconds);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;

 private:
  [[nodiscard]] QRectF rulerRect() const;
  [[nodiscard]] QRectF trackRect() const;
  [[nodiscard]] double timeForX(double x) const;
  [[nodiscard]] double xForTime(double t) const;
  void emitSeekAtX(double x);

  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  double currentSec_ = 0.0;
  double durationSec_ = 10.0;
  double workAreaStartSec_ = 0.0;
  double workAreaEndSec_ = 10.0;
  bool workAreaEnabled_ = false;
  int layerCount_ = 0;
  bool scrubbing_ = false;
};

}  // namespace iota::studio_qt
