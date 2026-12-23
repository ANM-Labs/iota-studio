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

#include <QString>
#include <QWidget>

class QLineEdit;

namespace iota::studio_qt {

/// Custom QPainter numeric scrubber styled exclusively from EditorSurfaceTokens.
/// Horizontal drag scrubs smoothly (Shift = 0.1x, Ctrl = 10x); click or double-click
/// opens an inline text editor for exact numeric entry.
class ScrubSpinBox : public QWidget {
  Q_OBJECT

 public:
  explicit ScrubSpinBox(QWidget* parent = nullptr);

  void setIntegerMode(bool integer);
  void setRange(double minVal, double maxVal, bool hasBounds);
  void setStep(double step);
  void setDecimals(int decimals);
  void setSuffix(const QString& suffix);
  void setValue(double value, bool emitSignals = false);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);

  [[nodiscard]] double value() const noexcept { return value_; }
  [[nodiscard]] int intValue() const noexcept;
  [[nodiscard]] QSize sizeHint() const override { return QSize(88, 22); }
  [[nodiscard]] QSize minimumSizeHint() const override { return QSize(56, 20); }

 Q_SIGNALS:
  void valueChanged(double value);
  void editCommitted(double value);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  void beginTextEdit();
  void finishTextEdit(bool commit);
  [[nodiscard]] double clampValue(double v) const noexcept;
  [[nodiscard]] QString formattedText() const;

  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  double value_ = 0.0;
  double minVal_ = 0.0;
  double maxVal_ = 1.0;
  double step_ = 0.01;
  int decimals_ = 3;
  bool hasBounds_ = false;
  bool integerMode_ = false;
  QString suffix_;

  bool pressed_ = false;
  bool dragging_ = false;
  double dragStartX_ = 0.0;
  double dragStartVal_ = 0.0;
  QLineEdit* lineEdit_ = nullptr;
};

}  // namespace iota::studio_qt
