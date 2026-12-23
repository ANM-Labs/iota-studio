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

#include "timeline_strip_widget.hpp"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace iota::studio_qt {

namespace {

constexpr double kSidePad = 14.0;
constexpr double kRulerHeight = 28.0;

QString formatRulerTick(double sec) {
  const int whole = static_cast<int>(std::floor(sec + 1e-6));
  const int mins = whole / 60;
  const int secs = whole % 60;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
  return QString::fromLatin1(buf);
}

}  // namespace

TimelineStripWidget::TimelineStripWidget(QWidget* parent) : QWidget(parent) {
  setMouseTracking(false);
  setMinimumHeight(96);
  setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void TimelineStripWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  update();
}

void TimelineStripWidget::setTimeState(double currentSec,
                                       double durationSec,
                                       double workAreaStartSec,
                                       double workAreaEndSec,
                                       bool workAreaEnabled) {
  const double safeDur = std::max(1.0, durationSec);
  if (std::abs(currentSec_ - currentSec) < 1e-4 &&
      std::abs(durationSec_ - safeDur) < 1e-4 &&
      std::abs(workAreaStartSec_ - workAreaStartSec) < 1e-4 &&
      std::abs(workAreaEndSec_ - workAreaEndSec) < 1e-4 &&
      workAreaEnabled_ == workAreaEnabled) {
    return;
  }
  currentSec_ = std::clamp(currentSec, 0.0, safeDur);
  durationSec_ = safeDur;
  workAreaStartSec_ = std::clamp(workAreaStartSec, 0.0, safeDur);
  workAreaEndSec_ = std::clamp(workAreaEndSec, workAreaStartSec_, safeDur);
  workAreaEnabled_ = workAreaEnabled;
  update();
}

void TimelineStripWidget::setLayerCount(int layerCount) {
  if (layerCount_ != layerCount) {
    layerCount_ = std::max(0, layerCount);
    update();
  }
}

QRectF TimelineStripWidget::rulerRect() const {
  return QRectF(kSidePad, 0.0, std::max(10.0, width() - kSidePad * 2.0), kRulerHeight);
}

QRectF TimelineStripWidget::trackRect() const {
  return QRectF(kSidePad, kRulerHeight + 4.0, std::max(10.0, width() - kSidePad * 2.0),
                std::max(24.0, height() - kRulerHeight - 12.0));
}

double TimelineStripWidget::timeForX(double x) const {
  const QRectF r = rulerRect();
  const double u = std::clamp((x - r.left()) / std::max(1.0, r.width()), 0.0, 1.0);
  return u * durationSec_;
}

double TimelineStripWidget::xForTime(double t) const {
  const QRectF r = rulerRect();
  const double u = std::clamp(t / std::max(1.0, durationSec_), 0.0, 1.0);
  return r.left() + u * r.width();
}

void TimelineStripWidget::emitSeekAtX(double x) {
  const double t = timeForX(x);
  currentSec_ = t;
  update();
  Q_EMIT seekRequested(t);
}

void TimelineStripWidget::mousePressEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) {
    scrubbing_ = true;
    emitSeekAtX(event->position().x());
    event->accept();
    return;
  }
  QWidget::mousePressEvent(event);
}

void TimelineStripWidget::mouseMoveEvent(QMouseEvent* event) {
  if (scrubbing_) {
    emitSeekAtX(event->position().x());
    event->accept();
    return;
  }
  QWidget::mouseMoveEvent(event);
}

void TimelineStripWidget::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && scrubbing_) {
    scrubbing_ = false;
    emitSeekAtX(event->position().x());
    event->accept();
    return;
  }
  QWidget::mouseReleaseEvent(event);
}

void TimelineStripWidget::paintEvent(QPaintEvent* /*event*/) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);

  // Panel background
  p.fillRect(rect(), tokens_.panelBg);

  // Ruler header background
  p.fillRect(QRectF(0.0, 0.0, width(), kRulerHeight), tokens_.rulerBg);
  p.setPen(QPen(tokens_.borderStrong, 1.0));
  p.drawLine(QPointF(0.0, kRulerHeight), QPointF(width(), kRulerHeight));

  const QRectF ruler = rulerRect();
  const QRectF track = trackRect();

  // Adaptive major tick spacing
  static constexpr double kSteps[] = {0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0};
  double majorStep = 10.0;
  for (double s : kSteps) {
    const double pxPerStep = (s / durationSec_) * ruler.width();
    if (pxPerStep >= 72.0) {
      majorStep = s;
      break;
    }
  }

  QFont rulerFont = p.font();
  rulerFont.setPointSizeF(std::max(7.5, rulerFont.pointSizeF() - 1.5));
  rulerFont.setStyleHint(QFont::Monospace);
  p.setFont(rulerFont);

  for (double t = 0.0; t <= durationSec_ + 1e-6; t += majorStep) {
    const double x = xForTime(t);
    p.setPen(QPen(tokens_.borderStrong, 1.0));
    p.drawLine(QPointF(x, kRulerHeight - 8.0), QPointF(x, kRulerHeight));

    p.setPen(QPen(tokens_.borderSubtle, 1.0));
    p.drawLine(QPointF(x, track.top()), QPointF(x, track.bottom()));

    p.setPen(tokens_.textSecondary);
    p.drawText(QRectF(x + 3.0, 2.0, 64.0, kRulerHeight - 10.0), Qt::AlignLeft | Qt::AlignVCenter,
               formatRulerTick(t));
  }

  // Alternating track rows background (Phase 1 shell preview)
  const int rows = std::max(1, std::min(layerCount_, 3));
  const double rowH = track.height() / rows;
  for (int i = 0; i < rows; ++i) {
    const QRectF rowRect(track.left(), track.top() + i * rowH, track.width(), rowH);
    p.fillRect(rowRect, (i % 2 == 0) ? tokens_.trackRowBg : tokens_.trackRowAltBg);
    p.setPen(QPen(tokens_.borderSubtle, 1.0));
    p.drawLine(rowRect.bottomLeft(), rowRect.bottomRight());
  }

  // Duration scrub bar
  const QRectF barRect(track.left(), track.top() + 8.0, track.width(), std::min(22.0, track.height() - 16.0));
  p.setPen(QPen(tokens_.borderStrong, 1.0));
  p.setBrush(tokens_.panelElevatedBg);
  p.drawRoundedRect(barRect, tokens_.radiusSm, tokens_.radiusSm);

  // Subtle decorative waveform baseline hint
  p.setPen(QPen(tokens_.waveformStroke, 1.2));
  const double midY = barRect.center().y();
  p.drawLine(QPointF(barRect.left() + 6.0, midY), QPointF(barRect.right() - 6.0, midY));

  p.setPen(tokens_.textMuted);
  p.drawText(barRect.adjusted(10.0, 0.0, -10.0, 0.0),
             Qt::AlignLeft | Qt::AlignVCenter,
             QStringLiteral("Phase 1 Timeline Strip — click or drag to scrub  (%1 layers)")
                 .arg(layerCount_));

  // Work-area span highlight
  if (workAreaEnabled_ && workAreaEndSec_ > workAreaStartSec_) {
    const double wx1 = xForTime(workAreaStartSec_);
    const double wx2 = xForTime(workAreaEndSec_);
    const QRectF waRect(wx1, track.top(), std::max(2.0, wx2 - wx1), track.height());
    p.fillRect(waRect, tokens_.workAreaFill);
    p.setPen(QPen(tokens_.workAreaBorder, 1.5));
    p.drawLine(QPointF(wx1, 0.0), QPointF(wx1, track.bottom()));
    p.drawLine(QPointF(wx2, 0.0), QPointF(wx2, track.bottom()));
  }

  // Track border
  p.setPen(QPen(tokens_.borderSubtle, 1.0));
  p.setBrush(Qt::NoBrush);
  p.drawRect(track);

  // Playhead line + diamond handle
  const double px = xForTime(currentSec_);
  p.setPen(QPen(tokens_.playheadColor, 1.75));
  p.drawLine(QPointF(px, 6.0), QPointF(px, height() - 4.0));

  QPolygonF diamond;
  diamond << QPointF(px, 3.0)
          << QPointF(px + 6.0, 10.0)
          << QPointF(px, 17.0)
          << QPointF(px - 6.0, 10.0);
  p.setPen(QPen(tokens_.playheadColor.darker(130), 1.0));
  p.setBrush(tokens_.playheadColor);
  p.drawPolygon(diamond);
}

}  // namespace iota::studio_qt
