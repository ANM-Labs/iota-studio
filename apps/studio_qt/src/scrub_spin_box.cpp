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

#include "scrub_spin_box.hpp"

#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>

#include <algorithm>
#include <cmath>

namespace iota::studio_qt {

ScrubSpinBox::ScrubSpinBox(QWidget* parent) : QWidget(parent) {
  setCursor(Qt::SizeHorCursor);
  setFixedHeight(22);
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ScrubSpinBox::setIntegerMode(bool integer) {
  integerMode_ = integer;
  if (integerMode_) {
    decimals_ = 0;
    step_ = std::max(1.0, std::round(step_));
  }
  update();
}

void ScrubSpinBox::setRange(double minVal, double maxVal, bool hasBounds) {
  minVal_ = minVal;
  maxVal_ = std::max(minVal, maxVal);
  hasBounds_ = hasBounds && (maxVal_ > minVal_);
  value_ = clampValue(value_);
  update();
}

void ScrubSpinBox::setStep(double step) {
  step_ = std::max(1e-6, step);
}

void ScrubSpinBox::setDecimals(int decimals) {
  decimals_ = std::clamp(decimals, 0, 6);
  update();
}

void ScrubSpinBox::setSuffix(const QString& suffix) {
  suffix_ = suffix;
  update();
}

void ScrubSpinBox::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  update();
}

int ScrubSpinBox::intValue() const noexcept {
  return static_cast<int>(std::llround(value_));
}

double ScrubSpinBox::clampValue(double v) const noexcept {
  if (integerMode_) {
    v = std::round(v);
  }
  if (hasBounds_) {
    v = std::clamp(v, minVal_, maxVal_);
  }
  return v;
}

void ScrubSpinBox::setValue(double value, bool emitSignals) {
  const double clamped = clampValue(value);
  if (std::abs(clamped - value_) <= 1e-9) {
    return;
  }
  value_ = clamped;
  update();
  if (emitSignals) {
    Q_EMIT valueChanged(value_);
  }
}

QString ScrubSpinBox::formattedText() const {
  QString s = integerMode_ ? QString::number(intValue())
                           : QString::number(value_, 'f', decimals_);
  if (!suffix_.isEmpty()) {
    s += suffix_;
  }
  return s;
}

void ScrubSpinBox::beginTextEdit() {
  if (lineEdit_) return;
  lineEdit_ = new QLineEdit(this);
  lineEdit_->setGeometry(rect());
  lineEdit_->setText(integerMode_ ? QString::number(intValue())
                                  : QString::number(value_, 'g', 7));
  lineEdit_->selectAll();
  lineEdit_->setFocus();
  lineEdit_->show();

  connect(lineEdit_, &QLineEdit::editingFinished, this, [this]() {
    finishTextEdit(true);
  });
}

void ScrubSpinBox::finishTextEdit(bool commit) {
  if (!lineEdit_) return;
  QLineEdit* ed = lineEdit_;
  lineEdit_ = nullptr;
  ed->disconnect(this);
  const QString rawText = ed->text().trimmed();
  ed->hide();
  ed->deleteLater();

  QPointer<ScrubSpinBox> self(this);
  if (commit) {
    bool ok = false;
    const double parsed = rawText.toDouble(&ok);
    if (ok) {
      const double clamped = clampValue(parsed);
      const bool changed = std::abs(clamped - value_) > 1e-9;
      value_ = clamped;
      if (changed) {
        Q_EMIT valueChanged(value_);
        if (!self) return;
      }
      Q_EMIT editCommitted(value_);
      if (!self) return;
    }
  }
  if (self) {
    self->update();
  }
}

void ScrubSpinBox::resizeEvent(QResizeEvent* event) {
  if (lineEdit_) {
    lineEdit_->setGeometry(rect());
  }
  QWidget::resizeEvent(event);
}

void ScrubSpinBox::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && !lineEdit_) {
    pressed_ = true;
    dragging_ = false;
    dragStartX_ = event->position().x();
    dragStartVal_ = value_;
    event->accept();
    return;
  }
  QWidget::mousePressEvent(event);
}

void ScrubSpinBox::mouseMoveEvent(QMouseEvent* event) {
  if (pressed_ && !lineEdit_) {
    const double dx = event->position().x() - dragStartX_;
    if (!dragging_ && std::abs(dx) >= 3.0) {
      dragging_ = true;
    }
    if (dragging_) {
      double scale = step_;
      if (event->modifiers() & Qt::ShiftModifier) scale *= 0.1;
      if (event->modifiers() & Qt::ControlModifier) scale *= 10.0;
      const double nextVal = hasBounds_
                                 ? (dragStartVal_ + (dx / std::max(120.0, static_cast<double>(width()))) *
                                                        (maxVal_ - minVal_) *
                                                        ((event->modifiers() & Qt::ShiftModifier) ? 0.1 : 1.0))
                                 : (dragStartVal_ + dx * scale);
      const double clamped = clampValue(nextVal);
      if (std::abs(clamped - value_) > 1e-9) {
        value_ = clamped;
        update();
        Q_EMIT valueChanged(value_);
      }
    }
    event->accept();
    return;
  }
  QWidget::mouseMoveEvent(event);
}

void ScrubSpinBox::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && pressed_) {
    const bool wasDragging = dragging_;
    pressed_ = false;
    dragging_ = false;
    if (wasDragging) {
      if (std::abs(value_ - dragStartVal_) > 1e-9) {
        Q_EMIT editCommitted(value_);
      }
    } else {
      beginTextEdit();
    }
    event->accept();
    return;
  }
  QWidget::mouseReleaseEvent(event);
}

void ScrubSpinBox::mouseDoubleClickEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) {
    pressed_ = false;
    dragging_ = false;
    beginTextEdit();
    event->accept();
    return;
  }
  QWidget::mouseDoubleClickEvent(event);
}

void ScrubSpinBox::paintEvent(QPaintEvent* /*event*/) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);

  const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
  p.setPen(QPen(dragging_ ? tokens_.accentPrimary : tokens_.borderStrong, 1.0));
  p.setBrush(tokens_.panelElevatedBg);
  p.drawRoundedRect(r, tokens_.radiusSm, tokens_.radiusSm);

  if (hasBounds_) {
    const double t = std::clamp((value_ - minVal_) / std::max(1e-9, maxVal_ - minVal_), 0.0, 1.0);
    if (t > 0.001) {
      const QRectF fill(r.left() + 1.0, r.top() + 1.0, (r.width() - 2.0) * t, r.height() - 2.0);
      p.setPen(Qt::NoPen);
      p.setBrush(tokens_.accentMuted);
      p.drawRoundedRect(fill, tokens_.radiusSm - 1.0, tokens_.radiusSm - 1.0);
    }
  }

  p.setPen(tokens_.textPrimary);
  QFont f = p.font();
  f.setStyleHint(QFont::Monospace);
  f.setPointSizeF(std::max(8.0, f.pointSizeF() - 0.5));
  p.setFont(f);
  p.drawText(r.adjusted(6.0, 0.0, -6.0, 0.0), Qt::AlignVCenter | Qt::AlignLeft, formattedText());
}

}  // namespace iota::studio_qt
