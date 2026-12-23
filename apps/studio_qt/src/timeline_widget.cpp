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

#include "timeline_widget.hpp"

#include "iota/editor_core/command_registry.hpp"
#include "iota/editor_core/edit_commands.hpp"
#include "iota/model/keyframes.hpp"
#include "iota/model/property_docs.hpp"

#include <QCheckBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QPushButton>
#include <QScrollBar>
#include <QTabBar>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

namespace iota::studio_qt {

namespace {

constexpr double kGutterWidth = 224.0;
constexpr double kRulerHeight = 28.0;
constexpr double kWaveformRowHeight = 36.0;
constexpr double kRowHeight = 24.0;
constexpr double kSubRowHeight = 21.0;

QString formatTickTime(double sec, int fps, bool showFrames) {
  const double s = std::max(0.0, sec);
  const int whole = static_cast<int>(std::floor(s + 1e-6));
  const int mins = whole / 60;
  const int secs = whole % 60;
  char buf[48];
  if (showFrames) {
    const int f = static_cast<int>(std::floor((s - whole) * std::max(1, fps) + 0.5)) % std::max(1, fps);
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", mins, secs, f);
  } else {
    std::snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
  }
  return QString::fromLatin1(buf);
}

QColor markerColorFor(const EditorSurfaceTokens& t, int colorIdx) {
  switch (colorIdx % 5) {
    case 0: return t.markerColor;
    case 1: return t.warning;
    case 2: return t.success;
    case 3: return t.danger;
    default: return t.accentPrimary;
  }
}

void drawKeyframeGlyph(QPainter& p,
                       const QPointF& center,
                       double radius,
                       iota::model::KeyframeEasing easing,
                       const QColor& fill,
                       const QColor& border) {
  p.setPen(QPen(border, 1.2));
  p.setBrush(fill);
  if (easing == iota::model::KeyframeEasing::Hold) {
    p.drawRect(QRectF(center.x() - radius * 0.78, center.y() - radius * 0.78,
                      radius * 1.56, radius * 1.56));
    return;
  }
  if (easing == iota::model::KeyframeEasing::EaseInOut) {
    QPolygonF hg;
    hg << QPointF(center.x() - radius * 0.75, center.y() - radius)
       << QPointF(center.x() + radius * 0.75, center.y() - radius)
       << QPointF(center.x() + radius * 0.35, center.y())
       << QPointF(center.x() + radius * 0.75, center.y() + radius)
       << QPointF(center.x() - radius * 0.75, center.y() + radius)
       << QPointF(center.x() - radius * 0.35, center.y());
    p.drawPolygon(hg);
    return;
  }
  if (easing == iota::model::KeyframeEasing::EaseIn) {
    QPolygonF tri;
    tri << QPointF(center.x() - radius * 0.8, center.y() - radius * 0.9)
        << QPointF(center.x() + radius * 0.9, center.y())
        << QPointF(center.x() - radius * 0.8, center.y() + radius * 0.9);
    p.drawPolygon(tri);
    return;
  }
  if (easing == iota::model::KeyframeEasing::EaseOut) {
    QPolygonF tri;
    tri << QPointF(center.x() + radius * 0.8, center.y() - radius * 0.9)
        << QPointF(center.x() - radius * 0.9, center.y())
        << QPointF(center.x() + radius * 0.8, center.y() + radius * 0.9);
    p.drawPolygon(tri);
    return;
  }
  QPolygonF dm;
  dm << QPointF(center.x(), center.y() - radius)
     << QPointF(center.x() + radius, center.y())
     << QPointF(center.x(), center.y() + radius)
     << QPointF(center.x() - radius, center.y());
  p.drawPolygon(dm);
}

struct TimelineRowDesc {
  bool isSubTrack = false;
  bool isCompHeader = false;
  int compIdx = 0;
  int elemIdx = -1;
  int trackIdx = -1;
  double y = 0.0;
  double h = kRowHeight;
};

}  // namespace

class TimelineCanvas : public QWidget {
 public:
  explicit TimelineCanvas(TimelineWidget* owner) : QWidget(owner), owner_(owner) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMinimumSize(320, 140);
  }

  double totalDurationSec() const {
    double dur = 10.0;
    if (owner_->audio_ && owner_->audio_->hasTrack()) {
      dur = std::max(dur, owner_->audio_->durationSeconds());
    }
    if (owner_->project_) {
      for (const auto& tr : owner_->project_->desktopTracks) {
        for (const auto& kf : tr.keyframes) {
          dur = std::max(dur, kf.timeSec + 1.0);
        }
      }
      if (owner_->project_->metadata.workAreaEndSec > 0.0) {
        dur = std::max(dur, owner_->project_->metadata.workAreaEndSec + 1.0);
      }
    }
    return dur;
  }

  int activeCompIdx() const {
    if (!owner_->project_ || owner_->project_->compositions.empty()) return -1;
    int ci = owner_->elemSel_ ? owner_->elemSel_->primaryCompIdx : 0;
    if (ci < 0 || ci >= static_cast<int>(owner_->project_->compositions.size())) ci = 0;
    return ci;
  }

  double compStartOffsetSec(int ci) const {
    if (!owner_->project_ || ci < 0 || ci >= static_cast<int>(owner_->project_->compositions.size())) {
      return 0.0;
    }
    return std::max(0.0, static_cast<double>(
                             owner_->project_->compositions[static_cast<size_t>(ci)].props.getFloat("startOffsetSec", 0.0f)));
  }

  double contentHeight() const {
    return buildRows(nullptr);
  }

  double buildRows(std::vector<TimelineRowDesc>* outRows) const {
    if (outRows) outRows->clear();
    const int ci = activeCompIdx();
    if (ci < 0 || !owner_->project_) return kRulerHeight + kWaveformRowHeight;
    const auto& comp = owner_->project_->compositions[static_cast<size_t>(ci)];
    double y = kRulerHeight + kWaveformRowHeight;

    // Gather tracks for this composition
    std::vector<int> compTracks;
    for (int ti = 0; ti < static_cast<int>(owner_->project_->desktopTracks.size()); ++ti) {
      const auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(ti)];
      if (tr.compositionIndex == ci && tr.elementIndex == -1 && !tr.keyframes.empty()) {
        compTracks.push_back(ti);
      }
    }
    if (!compTracks.empty()) {
      if (outRows) outRows->push_back({false, true, ci, -1, -1, y, kRowHeight});
      y += kRowHeight;
      if (owner_->expandedRows_.count({ci, -1}) > 0) {
        for (int ti : compTracks) {
          if (outRows) outRows->push_back({true, false, ci, -1, ti, y, kSubRowHeight});
          y += kSubRowHeight;
        }
      }
    }

    for (int ei = 0; ei < static_cast<int>(comp.elements.size()); ++ei) {
      if (outRows) outRows->push_back({false, false, ci, ei, -1, y, kRowHeight});
      y += kRowHeight;
      if (owner_->expandedRows_.count({ci, ei}) > 0) {
        for (int ti = 0; ti < static_cast<int>(owner_->project_->desktopTracks.size()); ++ti) {
          const auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(ti)];
          if (tr.compositionIndex == ci && tr.elementIndex == ei && !tr.keyframes.empty()) {
            if (outRows) outRows->push_back({true, false, ci, ei, ti, y, kSubRowHeight});
            y += kSubRowHeight;
          }
        }
      }
    }
    return y + 12.0;
  }

  void paintInto(QPainter& p, int w, int h) {
    const auto& t = owner_->tokens_;
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(0, 0, w, h, t.panelBg);

    const double laneX = kGutterWidth;
    const double laneW = std::max(40.0, w - kGutterWidth);
    const double viewStart = owner_->viewStartSec_;
    const double viewDur = std::max(0.25, owner_->viewDurationSec_);
    const double viewEnd = viewStart + viewDur;
    auto xForGlobal = [&](double sec) { return laneX + ((sec - viewStart) / viewDur) * laneW; };

    const int ci = activeCompIdx();
    const double compOffset = compStartOffsetSec(ci);
    std::vector<TimelineRowDesc> rows;
    buildRows(&rows);

    // Clip below ruler+waveform for scrolling rows
    p.save();
    p.setClipRect(QRectF(0.0, kRulerHeight + kWaveformRowHeight, w, std::max(0.0, h - kRulerHeight - kWaveformRowHeight)));

    for (size_t ri = 0; ri < rows.size(); ++ri) {
      const auto& row = rows[ri];
      const double drawY = row.y - owner_->scrollY_;
      if (drawY + row.h < kRulerHeight + kWaveformRowHeight || drawY > h) continue;

      const bool isSelectedLayer =
          !row.isSubTrack && !row.isCompHeader && owner_->elemSel_ &&
          owner_->elemSel_->isElementSelected(row.compIdx, row.elemIdx);

      QColor bg = (ri % 2 == 0) ? t.trackRowBg : t.trackRowAltBg;
      if (row.isSubTrack) bg = t.panelBg;
      if (isSelectedLayer) bg = t.accentMuted;
      p.fillRect(QRectF(0.0, drawY, w, row.h), bg);
      p.setPen(QPen(t.borderSubtle, 1.0));
      p.drawLine(QPointF(0.0, drawY + row.h), QPointF(w, drawY + row.h));

      if (!owner_->project_ || ci < 0) continue;
      const auto& comp = owner_->project_->compositions[static_cast<size_t>(ci)];

      if (!row.isSubTrack) {
        // Left gutter: disclosure + label
        const bool hasTracks = rowHasTracks(row.compIdx, row.elemIdx);
        const bool isExp = owner_->expandedRows_.count({row.compIdx, row.elemIdx}) > 0;
        if (hasTracks) {
          p.setPen(t.textSecondary);
          p.drawText(QRectF(6.0, drawY, 16.0, row.h), Qt::AlignCenter,
                     isExp ? QStringLiteral("v") : QStringLiteral(">"));
        }

        if (row.isCompHeader) {
          p.setPen(t.textPrimary);
          p.drawText(QRectF(24.0, drawY, kGutterWidth - 30.0, row.h),
                     Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Comp Properties"));
        } else {
          const auto& el = comp.elements[static_cast<size_t>(row.elemIdx)];
          const bool vis = el.props.getBool("visible", true);
          p.setPen(Qt::NoPen);
          p.setBrush(vis ? t.success : t.textMuted);
          p.drawEllipse(QPointF(28.0, drawY + row.h * 0.5), 3.2, 3.2);

          p.setPen(vis ? t.textPrimary : t.textMuted);
          const QString lbl = QString::fromStdString(el.displayName);
          p.drawText(QRectF(38.0, drawY, kGutterWidth - 44.0, row.h),
                     Qt::AlignVCenter | Qt::AlignLeft,
                     p.fontMetrics().elidedText(lbl, Qt::ElideRight, static_cast<int>(kGutterWidth - 48.0)));

          // Clip duration bar in timeline lane
          if (iota::model::elementSupportsTimelineTrim(el.type)) {
            const double inG = compOffset + std::max(0.0f, el.props.getFloat("inPointSec", 0.0f));
            const float rawOut = el.props.getFloat("outPointSec", -1.0f);
            const double outG = (rawOut > 0.0f) ? (compOffset + rawOut) : totalDurationSec();
            const double x0 = std::max(laneX, xForGlobal(inG));
            const double x1 = std::min(static_cast<double>(w), xForGlobal(outG));
            if (x1 > x0 + 2.0) {
              const QRectF bar(x0, drawY + 3.0, x1 - x0, row.h - 6.0);
              QColor barFill = isSelectedLayer ? t.accentPrimary : t.waveformFill;
              barFill.setAlpha(isSelectedLayer ? 120 : 88);
              p.setPen(QPen(isSelectedLayer ? t.accentHover : t.borderStrong, 1.0));
              p.setBrush(barFill);
              p.drawRoundedRect(bar, 2.5, 2.5);
            }
          }
        }

        // Summary keyframe ticks when collapsed
        if (hasTracks && !isExp) {
          for (const auto& tr : owner_->project_->desktopTracks) {
            if (tr.compositionIndex != row.compIdx || tr.elementIndex != row.elemIdx) continue;
            for (const auto& kf : tr.keyframes) {
              const double kx = xForGlobal(compOffset + kf.timeSec);
              if (kx < laneX - 4.0 || kx > w + 4.0) continue;
              drawKeyframeGlyph(p, QPointF(kx, drawY + row.h * 0.5), 3.6,
                                iota::model::KeyframeEasing::Linear, t.keyframeColor, t.panelBg);
            }
          }
        }
      } else {
        // Sub-track property row
        const auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(row.trackIdx)];
        const iota::model::ElementType ownerType =
            (row.elemIdx >= 0 && row.elemIdx < static_cast<int>(comp.elements.size()))
                ? comp.elements[static_cast<size_t>(row.elemIdx)].type
                : iota::model::ElementType::Composition;
        const QString disp = QString::fromStdString(
            iota::model::formatPropertyDisplayName(ownerType, tr.propertyPath));
        p.setPen(t.textSecondary);
        p.drawText(QRectF(42.0, drawY, kGutterWidth - 92.0, row.h),
                   Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(disp, Qt::ElideRight, static_cast<int>(kGutterWidth - 96.0)));

        // Mini < ◆ > controls
        p.setPen(t.textMuted);
        p.drawText(QRectF(kGutterWidth - 48.0, drawY, 14.0, row.h), Qt::AlignCenter, QStringLiteral("<"));
        p.drawText(QRectF(kGutterWidth - 33.0, drawY, 14.0, row.h), Qt::AlignCenter, QStringLiteral("◆"));
        p.drawText(QRectF(kGutterWidth - 18.0, drawY, 14.0, row.h), Qt::AlignCenter, QStringLiteral(">"));

        for (int ki = 0; ki < static_cast<int>(tr.keyframes.size()); ++ki) {
          const auto& kf = tr.keyframes[static_cast<size_t>(ki)];
          const double kx = xForGlobal(compOffset + kf.timeSec);
          if (kx < laneX - 8.0 || kx > w + 8.0) continue;
          const bool sel = owner_->keySel_ && owner_->keySel_->isKeySelected(row.trackIdx, ki);
          drawKeyframeGlyph(p, QPointF(kx, drawY + row.h * 0.5), 5.2, kf.easing,
                            sel ? t.keyframeSelectedColor : t.keyframeColor,
                            sel ? t.textPrimary : t.borderStrong);
        }
      }
    }
    p.restore();

    // Waveform header row (cached mip-pyramid bins!)
    p.fillRect(QRectF(0.0, kRulerHeight, w, kWaveformRowHeight), t.panelElevatedBg);
    p.setPen(t.textSecondary);
    QString trackLbl = QStringLiteral("No audio loaded");
    if (owner_->audio_ && owner_->audio_->hasTrack()) {
      trackLbl = QString::fromStdString(owner_->audio_->currentTitle());
      if (trackLbl.isEmpty()) trackLbl = QStringLiteral("Audio Track");
    }
    p.drawText(QRectF(10.0, kRulerHeight, kGutterWidth - 16.0, kWaveformRowHeight),
               Qt::AlignVCenter | Qt::AlignLeft,
               p.fontMetrics().elidedText(trackLbl, Qt::ElideRight, static_cast<int>(kGutterWidth - 20.0)));

    ensureWaveformCache(static_cast<int>(laneW), viewStart, viewEnd);
    const double midY = kRulerHeight + kWaveformRowHeight * 0.5;
    const double halfAmp = kWaveformRowHeight * 0.44;
    if (!waveformCache_.empty()) {
      QPainterPath wavePath;
      const size_t n = waveformCache_.size();
      wavePath.moveTo(laneX, midY);
      for (size_t i = 0; i < n; ++i) {
        const double x = laneX + static_cast<double>(i);
        wavePath.lineTo(x, midY - std::clamp(waveformCache_[i].maxVal, -1.0f, 1.0f) * halfAmp);
      }
      for (size_t i = n; i-- > 0;) {
        const double x = laneX + static_cast<double>(i);
        wavePath.lineTo(x, midY - std::clamp(waveformCache_[i].minVal, -1.0f, 1.0f) * halfAmp);
      }
      wavePath.closeSubpath();
      p.setPen(QPen(t.waveformStroke, 0.8));
      p.setBrush(t.waveformFill);
      p.drawPath(wavePath);
    } else {
      p.setPen(QPen(t.borderSubtle, 1.0));
      p.drawLine(QPointF(laneX, midY), QPointF(w, midY));
    }

    // Time ruler header
    p.fillRect(QRectF(0.0, 0.0, w, kRulerHeight), t.rulerBg);
    p.setPen(t.textMuted);
    p.drawText(QRectF(10.0, 0.0, kGutterWidth - 16.0, kRulerHeight),
               Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Layer / Property"));

    static constexpr double kSteps[] = {0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0};
    double step = 10.0;
    for (double s : kSteps) {
      if ((s / viewDur) * laneW >= 78.0) {
        step = s;
        break;
      }
    }
    const bool showFrames = step < 1.0;
    const double firstTick = std::floor(viewStart / step) * step;
    QFont rf = p.font();
    rf.setPointSizeF(std::max(7.5, rf.pointSizeF() - 1.5));
    rf.setStyleHint(QFont::Monospace);
    p.setFont(rf);

    for (double sec = firstTick; sec <= viewEnd + step; sec += step) {
      const double x = xForGlobal(sec);
      if (x < laneX - 2.0 || x > w + 2.0) continue;
      p.setPen(QPen(t.borderStrong, 1.0));
      p.drawLine(QPointF(x, kRulerHeight - 9.0), QPointF(x, kRulerHeight));
      p.setPen(t.textSecondary);
      p.drawText(QRectF(x + 3.0, 2.0, 72.0, kRulerHeight - 10.0),
                 Qt::AlignLeft | Qt::AlignVCenter, formatTickTime(sec, owner_->targetFps_, showFrames));
    }

    // Work area overlay
    if (owner_->project_) {
      const auto& meta = owner_->project_->metadata;
      if (meta.workAreaStartSec >= 0.0 || meta.workAreaEndSec > 0.0) {
        const double waS = std::max(0.0, meta.workAreaStartSec);
        const double waE = meta.workAreaEndSec > waS ? meta.workAreaEndSec : totalDurationSec();
        const double x1 = std::clamp(xForGlobal(waS), laneX, static_cast<double>(w));
        const double x2 = std::clamp(xForGlobal(waE), laneX, static_cast<double>(w));
        if (x2 > x1) {
          p.fillRect(QRectF(x1, kRulerHeight, x2 - x1, h - kRulerHeight), t.workAreaFill);
          p.setPen(QPen(t.workAreaBorder, 2.0));
          p.drawLine(QPointF(x1, 0.0), QPointF(x1, h));
          p.drawLine(QPointF(x2, 0.0), QPointF(x2, h));
        }
      }

      // Markers
      for (const auto& m : meta.markers) {
        const double mx = xForGlobal(m.timeSec);
        if (mx < laneX - 6.0 || mx > w + 6.0) continue;
        const QColor mc = markerColorFor(t, m.colorIndex);
        QPolygonF flag;
        flag << QPointF(mx, kRulerHeight - 1.0)
             << QPointF(mx - 5.0, kRulerHeight - 10.0)
             << QPointF(mx + 5.0, kRulerHeight - 10.0);
        p.setPen(QPen(mc.darker(130), 1.0));
        p.setBrush(mc);
        p.drawPolygon(flag);
        if (!m.label.empty()) {
          p.setPen(mc);
          p.drawText(QRectF(mx + 6.0, kRulerHeight - 15.0, 90.0, 14.0),
                     Qt::AlignLeft | Qt::AlignVCenter, QString::fromStdString(m.label));
        }
      }
    }

    // Marquee selection rectangle
    if (dragMode_ == DragMode::Marquee) {
      const QRectF mq = QRectF(dragStartPos_, dragCurPos_).normalized();
      QColor fill = t.accentMuted;
      fill.setAlpha(60);
      p.setPen(QPen(t.accentPrimary, 1.0, Qt::DashLine));
      p.setBrush(fill);
      p.drawRect(mq);
    }

    // Gutter divider & header borders
    p.setPen(QPen(t.borderStrong, 1.0));
    p.drawLine(QPointF(laneX, 0.0), QPointF(laneX, h));
    p.drawLine(QPointF(0.0, kRulerHeight), QPointF(w, kRulerHeight));
    p.drawLine(QPointF(0.0, kRulerHeight + kWaveformRowHeight), QPointF(w, kRulerHeight + kWaveformRowHeight));

    // Playhead
    const double px = xForGlobal(owner_->globalTimeSec_);
    if (px >= laneX - 6.0 && px <= w + 6.0) {
      p.setPen(QPen(t.playheadColor, 1.75));
      p.drawLine(QPointF(px, 6.0), QPointF(px, h));
      QPolygonF dm;
      dm << QPointF(px, 2.0) << QPointF(px + 6.0, 9.0) << QPointF(px, 16.0) << QPointF(px - 6.0, 9.0);
      p.setPen(QPen(t.playheadColor.darker(130), 1.0));
      p.setBrush(t.playheadColor);
      p.drawPolygon(dm);
    }
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    QPainter p(this);
    paintInto(p, width(), height());
  }

  void mousePressEvent(QMouseEvent* event) override {
    setFocus(Qt::MouseFocusReason);
    if (!owner_->project_) return;

    const QPointF pos = event->position();
    dragStartPos_ = pos;
    dragCurPos_ = pos;
    const double laneX = kGutterWidth;
    const double laneW = std::max(40.0, width() - kGutterWidth);
    const double viewDur = std::max(0.25, owner_->viewDurationSec_);
    auto globalAtX = [&](double x) {
      return owner_->viewStartSec_ + ((x - laneX) / laneW) * viewDur;
    };
    const int ci = activeCompIdx();
    const double compOff = compStartOffsetSec(ci);

    if (event->button() == Qt::MiddleButton) {
      dragMode_ = DragMode::Pan;
      dragStartView_ = owner_->viewStartSec_;
      event->accept();
      return;
    }

    if (event->button() == Qt::RightButton) {
      showContextMenu(pos, globalAtX(pos.x()));
      event->accept();
      return;
    }

    if (event->button() != Qt::LeftButton) {
      QWidget::mousePressEvent(event);
      return;
    }

    // Ruler scrub / marker jump
    if (pos.y() <= kRulerHeight && pos.x() >= laneX) {
      const double tHit = globalAtX(pos.x());
      for (const auto& m : owner_->project_->metadata.markers) {
        const double mx = laneX + ((m.timeSec - owner_->viewStartSec_) / viewDur) * laneW;
        if (std::abs(pos.x() - mx) <= 6.0 && pos.y() >= kRulerHeight - 13.0) {
          Q_EMIT owner_->seekRequested(m.timeSec);
          event->accept();
          return;
        }
      }
      dragMode_ = DragMode::Scrub;
      Q_EMIT owner_->seekRequested(snapTime(std::max(0.0, tHit)));
      event->accept();
      return;
    }

    // Check work area handles
    if (pos.x() >= laneX) {
      const auto& meta = owner_->project_->metadata;
      if (meta.workAreaStartSec >= 0.0) {
        const double x1 = laneX + ((meta.workAreaStartSec - owner_->viewStartSec_) / viewDur) * laneW;
        if (std::abs(pos.x() - x1) <= 5.0 && pos.y() <= kRulerHeight + kWaveformRowHeight) {
          dragMode_ = DragMode::WorkAreaStart;
          event->accept();
          return;
        }
      }
      if (meta.workAreaEndSec > 0.0) {
        const double x2 = laneX + ((meta.workAreaEndSec - owner_->viewStartSec_) / viewDur) * laneW;
        if (std::abs(pos.x() - x2) <= 5.0 && pos.y() <= kRulerHeight + kWaveformRowHeight) {
          dragMode_ = DragMode::WorkAreaEnd;
          event->accept();
          return;
        }
      }
    }

    // Row hit test
    std::vector<TimelineRowDesc> rows;
    buildRows(&rows);
    const double contentY = pos.y() + owner_->scrollY_;
    for (const auto& row : rows) {
      if (contentY < row.y || contentY > row.y + row.h) continue;

      if (pos.x() < laneX) {
        if (!row.isSubTrack) {
          if (pos.x() < 24.0 && rowHasTracks(row.compIdx, row.elemIdx)) {
            const auto key = std::make_pair(row.compIdx, row.elemIdx);
            if (!owner_->expandedRows_.erase(key)) owner_->expandedRows_.insert(key);
            owner_->syncScrollBars();
            update();
            event->accept();
            return;
          }
          if (owner_->elemSel_) {
            if (row.isCompHeader) owner_->elemSel_->selectComposition(row.compIdx);
            else owner_->elemSel_->selectSingleElement(row.compIdx, row.elemIdx);
            Q_EMIT owner_->selectionChanged();
          }
          update();
          event->accept();
          return;
        } else {
          // Mini < ◆ > buttons
          const double rel = pos.x() - (kGutterWidth - 48.0);
          if (rel >= 0.0 && row.trackIdx >= 0) {
            const auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(row.trackIdx)];
            const double localNow = std::max(0.0, owner_->globalTimeSec_ - compOff);
            if (rel < 15.0) {
              if (auto prev = iota::model::findPrevKeyframeTime(
                      owner_->project_->desktopTracks, row.compIdx, row.elemIdx, tr.propertyPath, localNow)) {
                Q_EMIT owner_->seekRequested(compOff + *prev);
              }
            } else if (rel < 30.0) {
              const double tol = iota::model::keyframeTimeToleranceForFps(owner_->targetFps_);
              if (iota::model::findKeyframeIndexAtTime(tr, localNow, tol) >= 0) {
                iota::model::removeKeyframeAtTime(
                    owner_->project_->desktopTracks, row.compIdx, row.elemIdx, tr.propertyPath, localNow, tol);
                Q_EMIT owner_->timelineMutated(false, QStringLiteral("Remove Keyframe"), false);
              } else {
                const auto& bag = (row.elemIdx >= 0)
                                      ? owner_->project_->compositions[static_cast<size_t>(row.compIdx)].elements[static_cast<size_t>(row.elemIdx)].props
                                      : owner_->project_->compositions[static_cast<size_t>(row.compIdx)].props;
                iota::model::KeyframeValueType vt = tr.valueType;
                const auto val = iota::model::readPropertyAsKeyframeValue(bag, tr.propertyPath, &vt);
                iota::model::upsertKeyframePreservingEasing(
                    owner_->project_->desktopTracks, row.compIdx, row.elemIdx, tr.propertyPath, vt, localNow, val, tol);
                Q_EMIT owner_->timelineMutated(false, QStringLiteral("Add Keyframe"), false);
              }
              update();
            } else {
              if (auto next = iota::model::findNextKeyframeTime(
                      owner_->project_->desktopTracks, row.compIdx, row.elemIdx, tr.propertyPath, localNow)) {
                Q_EMIT owner_->seekRequested(compOff + *next);
              }
            }
            event->accept();
            return;
          }
        }
      } else {
        // Right timeline lane hit test
        if (row.isSubTrack && row.trackIdx >= 0) {
          const auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(row.trackIdx)];
          for (int ki = 0; ki < static_cast<int>(tr.keyframes.size()); ++ki) {
            const double kx = laneX + ((compOff + tr.keyframes[static_cast<size_t>(ki)].timeSec - owner_->viewStartSec_) / viewDur) * laneW;
            if (std::abs(pos.x() - kx) <= 7.0) {
              const bool shift = (event->modifiers() & Qt::ShiftModifier);
              if (owner_->keySel_) {
                if (!shift && !owner_->keySel_->isKeySelected(row.trackIdx, ki)) {
                  owner_->keySel_->selectSingleKey(row.trackIdx, ki);
                } else if (shift) {
                  auto& sel = owner_->keySel_->selectedKeys;
                  iota::editor_core::SelectedKeyRef ref{row.trackIdx, ki};
                  const auto it = std::find(sel.begin(), sel.end(), ref);
                  if (it != sel.end()) sel.erase(it);
                  else sel.push_back(ref);
                  owner_->keySel_->syncPrimaryKeyFromSelection();
                }
              }
              beginKeyDrag(globalAtX(pos.x()), (event->modifiers() & Qt::AltModifier) != 0);
              update();
              event->accept();
              return;
            }
          }
          // Empty sub-track space -> marquee select
          if (!(event->modifiers() & Qt::ShiftModifier) && owner_->keySel_) {
            owner_->keySel_->clearKeySelection();
          }
          dragMode_ = DragMode::Marquee;
          update();
          event->accept();
          return;
        }

        if (!row.isSubTrack && !row.isCompHeader && ci >= 0) {
          auto& el = owner_->project_->compositions[static_cast<size_t>(ci)].elements[static_cast<size_t>(row.elemIdx)];
          if (owner_->elemSel_) {
            owner_->elemSel_->selectSingleElement(ci, row.elemIdx);
            Q_EMIT owner_->selectionChanged();
          }
          if (iota::model::elementSupportsTimelineTrim(el.type)) {
            const double inG = compOff + std::max(0.0f, el.props.getFloat("inPointSec", 0.0f));
            const float rawOut = el.props.getFloat("outPointSec", -1.0f);
            const double outG = (rawOut > 0.0f) ? (compOff + rawOut) : totalDurationSec();
            const double x0 = laneX + ((inG - owner_->viewStartSec_) / viewDur) * laneW;
            const double x1 = laneX + ((outG - owner_->viewStartSec_) / viewDur) * laneW;
            dragClipCompIdx_ = ci;
            dragClipElemIdx_ = row.elemIdx;
            dragClipOrigIn_ = std::max(0.0f, el.props.getFloat("inPointSec", 0.0f));
            dragClipOrigOut_ = rawOut;
            dragAnchorGlobal_ = globalAtX(pos.x());
            dragSlipLastDelta_ = 0.0;
            if (std::abs(pos.x() - x0) <= 6.0) {
              dragMode_ = DragMode::TrimIn;
            } else if (std::abs(pos.x() - x1) <= 6.0) {
              dragMode_ = DragMode::TrimOut;
            } else if (pos.x() >= x0 && pos.x() <= x1) {
              dragMode_ = DragMode::SlipClip;
            }
          }
          update();
          event->accept();
          return;
        }
      }
    }

    if (pos.x() >= laneX) {
      if (!(event->modifiers() & Qt::ShiftModifier) && owner_->keySel_) {
        owner_->keySel_->clearKeySelection();
      }
      dragMode_ = DragMode::Marquee;
      update();
    }
  }

  void mouseMoveEvent(QMouseEvent* event) override {
    if (dragMode_ == DragMode::None || !owner_->project_) {
      QWidget::mouseMoveEvent(event);
      return;
    }
    const QPointF pos = event->position();
    dragCurPos_ = pos;
    const double laneX = kGutterWidth;
    const double laneW = std::max(40.0, width() - kGutterWidth);
    const double viewDur = std::max(0.25, owner_->viewDurationSec_);
    auto globalAtX = [&](double x) {
      return owner_->viewStartSec_ + ((x - laneX) / laneW) * viewDur;
    };

    if (dragMode_ == DragMode::Pan) {
      const double dt = -((pos.x() - dragStartPos_.x()) / laneW) * viewDur;
      owner_->viewStartSec_ = std::clamp(dragStartView_ + dt, 0.0,
                                         std::max(0.0, totalDurationSec() - viewDur * 0.25));
      owner_->syncScrollBars();
      update();
    } else if (dragMode_ == DragMode::Scrub) {
      Q_EMIT owner_->seekRequested(snapTime(std::max(0.0, globalAtX(pos.x()))));
    } else if (dragMode_ == DragMode::WorkAreaStart) {
      const double t = snapTime(std::max(0.0, globalAtX(pos.x())));
      owner_->project_->metadata.workAreaStartSec = t;
      Q_EMIT owner_->timelineMutated(true, QStringLiteral("Adjust Work Area"), false);
      update();
    } else if (dragMode_ == DragMode::WorkAreaEnd) {
      const double t = snapTime(std::max(0.05, globalAtX(pos.x())));
      owner_->project_->metadata.workAreaEndSec = t;
      Q_EMIT owner_->timelineMutated(true, QStringLiteral("Adjust Work Area"), false);
      update();
    } else if (dragMode_ == DragMode::TrimIn || dragMode_ == DragMode::TrimOut || dragMode_ == DragMode::SlipClip) {
      if (dragClipCompIdx_ >= 0 && dragClipCompIdx_ < static_cast<int>(owner_->project_->compositions.size())) {
        auto& comp = owner_->project_->compositions[static_cast<size_t>(dragClipCompIdx_)];
        if (dragClipElemIdx_ >= 0 && dragClipElemIdx_ < static_cast<int>(comp.elements.size())) {
          auto& el = comp.elements[static_cast<size_t>(dragClipElemIdx_)];
          const double curDelta = snapTime(globalAtX(pos.x())) - snapTime(dragAnchorGlobal_);
          if (dragMode_ == DragMode::TrimIn) {
            float newIn = static_cast<float>(std::max(0.0, dragClipOrigIn_ + curDelta));
            if (dragClipOrigOut_ > 0.0f) newIn = std::min(newIn, dragClipOrigOut_ - 0.05f);
            el.props.setFloat("inPointSec", newIn, 0.0f, 3600.0f, "9_timeline");
          } else if (dragMode_ == DragMode::TrimOut) {
            const float baseOut = dragClipOrigOut_ > 0.0f ? dragClipOrigOut_ : static_cast<float>(totalDurationSec());
            const float newOut = static_cast<float>(std::max(dragClipOrigIn_ + 0.05, baseOut + curDelta));
            el.props.setFloat("outPointSec", newOut, -1.0f, 3600.0f, "9_timeline");
          } else if (dragMode_ == DragMode::SlipClip) {
            const double clampedDelta = std::max(-static_cast<double>(dragClipOrigIn_), curDelta);
            const double stepShift = clampedDelta - dragSlipLastDelta_;
            dragSlipLastDelta_ = clampedDelta;
            el.props.setFloat("inPointSec", static_cast<float>(dragClipOrigIn_ + clampedDelta), 0.0f, 3600.0f, "9_timeline");
            if (dragClipOrigOut_ > 0.0f) {
              el.props.setFloat("outPointSec", static_cast<float>(dragClipOrigOut_ + clampedDelta), -1.0f, 3600.0f, "9_timeline");
            }
            if (std::abs(stepShift) > 1e-6) {
              iota::model::shiftLayerKeyframes(owner_->project_->desktopTracks, dragClipCompIdx_, dragClipElemIdx_, stepShift);
            }
          }
          Q_EMIT owner_->timelineMutated(true, QStringLiteral("Edit Layer Clip"), false);
          update();
        }
      }
    } else if (dragMode_ == DragMode::MoveKeys || dragMode_ == DragMode::StretchKeys) {
      const double curG = globalAtX(pos.x());
      const double delta = snapTime(curG) - snapTime(dragAnchorGlobal_);
      if (dragMode_ == DragMode::MoveKeys) {
        for (const auto& orig : dragKeyOrigTimes_) {
          auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(orig.trackIdx)];
          if (orig.keyIdx >= 0 && orig.keyIdx < static_cast<int>(tr.keyframes.size())) {
            tr.keyframes[static_cast<size_t>(orig.keyIdx)].timeSec = std::max(0.0, orig.timeSec + delta);
          }
        }
      } else {
        // Proportional stretch around opposite anchor time
        const double origSpan = dragStretchEdge_ - dragStretchAnchor_;
        if (std::abs(origSpan) > 1e-5) {
          const double nextSpan = origSpan + delta;
          const double ratio = std::clamp(nextSpan / origSpan, 0.05, 20.0);
          for (const auto& orig : dragKeyOrigTimes_) {
            auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(orig.trackIdx)];
            if (orig.keyIdx >= 0 && orig.keyIdx < static_cast<int>(tr.keyframes.size())) {
              tr.keyframes[static_cast<size_t>(orig.keyIdx)].timeSec =
                  std::max(0.0, dragStretchAnchor_ + (orig.timeSec - dragStretchAnchor_) * ratio);
            }
          }
        }
      }
      Q_EMIT owner_->timelineMutated(true, QStringLiteral("Move Keyframes"), false);
      update();
    } else if (dragMode_ == DragMode::Marquee) {
      update();
    }
    event->accept();
  }

  void mouseReleaseEvent(QMouseEvent* event) override {
    if (dragMode_ == DragMode::None) {
      QWidget::mouseReleaseEvent(event);
      return;
    }
    const DragMode finishedMode = dragMode_;
    dragMode_ = DragMode::None;

    if (finishedMode == DragMode::Marquee && owner_->project_ && owner_->keySel_) {
      const QRectF mq = QRectF(dragStartPos_, dragCurPos_).normalized();
      const double laneX = kGutterWidth;
      const double laneW = std::max(40.0, width() - kGutterWidth);
      const double viewDur = std::max(0.25, owner_->viewDurationSec_);
      const double compOff = compStartOffsetSec(activeCompIdx());
      std::vector<TimelineRowDesc> rows;
      buildRows(&rows);
      for (const auto& row : rows) {
        if (!row.isSubTrack || row.trackIdx < 0) continue;
        const double cy = (row.y - owner_->scrollY_) + row.h * 0.5;
        if (cy < mq.top() || cy > mq.bottom()) continue;
        const auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(row.trackIdx)];
        for (int ki = 0; ki < static_cast<int>(tr.keyframes.size()); ++ki) {
          const double kx = laneX + ((compOff + tr.keyframes[static_cast<size_t>(ki)].timeSec - owner_->viewStartSec_) / viewDur) * laneW;
          if (kx >= mq.left() && kx <= mq.right()) {
            iota::editor_core::SelectedKeyRef ref{row.trackIdx, ki};
            auto& sel = owner_->keySel_->selectedKeys;
            if (std::find(sel.begin(), sel.end(), ref) == sel.end()) {
              sel.push_back(ref);
            }
          }
        }
      }
      owner_->keySel_->syncPrimaryKeyFromSelection();
    } else if (finishedMode == DragMode::MoveKeys || finishedMode == DragMode::StretchKeys) {
      // Keep keyframes sorted by time after drag and clamp selection
      if (owner_->project_) {
        for (auto& tr : owner_->project_->desktopTracks) {
          std::sort(tr.keyframes.begin(), tr.keyframes.end(),
                    [](const auto& a, const auto& b) { return a.timeSec < b.timeSec; });
        }
      }
      if (owner_->keySel_ && owner_->project_) {
        owner_->keySel_->clampToProject(*owner_->project_);
      }
      Q_EMIT owner_->timelineMutated(false,
                                     finishedMode == DragMode::StretchKeys
                                         ? QStringLiteral("Stretch Keyframes")
                                         : QStringLiteral("Move Keyframes"),
                                     false);
    } else if (finishedMode == DragMode::TrimIn || finishedMode == DragMode::TrimOut || finishedMode == DragMode::SlipClip) {
      Q_EMIT owner_->timelineMutated(false,
                                     finishedMode == DragMode::SlipClip
                                         ? QStringLiteral("Slip Layer Clip")
                                         : QStringLiteral("Trim Layer Clip"),
                                     false);
    } else if (finishedMode == DragMode::WorkAreaStart || finishedMode == DragMode::WorkAreaEnd) {
      Q_EMIT owner_->timelineMutated(false, QStringLiteral("Adjust Work Area"), false);
    }
    update();
    event->accept();
  }

  void wheelEvent(QWheelEvent* event) override {
    const double dy = event->angleDelta().y();
    const double dx = event->angleDelta().x();
    if (event->modifiers() & Qt::ControlModifier) {
      const double factor = dy > 0 ? 0.8 : 1.25;
      const double maxDur = std::max(2.0, totalDurationSec());
      const double laneW = std::max(40.0, width() - kGutterWidth);
      const double anchorU = std::clamp((event->position().x() - kGutterWidth) / laneW, 0.0, 1.0);
      const double anchorSec = owner_->viewStartSec_ + anchorU * owner_->viewDurationSec_;
      owner_->viewDurationSec_ = std::clamp(owner_->viewDurationSec_ * factor, 0.5, maxDur * 1.5);
      owner_->viewStartSec_ = std::clamp(anchorSec - anchorU * owner_->viewDurationSec_, 0.0,
                                         std::max(0.0, maxDur - owner_->viewDurationSec_ * 0.25));
      owner_->syncScrollBars();
      update();
      event->accept();
      return;
    }
    if (event->modifiers() & Qt::ShiftModifier || std::abs(dx) > std::abs(dy)) {
      const double delta = (std::abs(dx) > std::abs(dy) ? -dx : -dy) / 120.0;
      owner_->viewStartSec_ = std::clamp(owner_->viewStartSec_ + delta * owner_->viewDurationSec_ * 0.15,
                                         0.0, std::max(0.0, totalDurationSec() - owner_->viewDurationSec_ * 0.25));
      owner_->syncScrollBars();
      update();
      event->accept();
      return;
    }
    owner_->scrollY_ = std::max(0, owner_->scrollY_ - static_cast<int>(dy / 3.0));
    owner_->syncScrollBars();
    update();
    event->accept();
  }

 private:
  enum class DragMode {
    None,
    Scrub,
    Pan,
    Marquee,
    WorkAreaStart,
    WorkAreaEnd,
    TrimIn,
    TrimOut,
    SlipClip,
    MoveKeys,
    StretchKeys,
  };

  struct OrigKeyTime {
    int trackIdx = -1;
    int keyIdx = -1;
    double timeSec = 0.0;
  };

  bool rowHasTracks(int ci, int ei) const {
    if (!owner_->project_) return false;
    for (const auto& tr : owner_->project_->desktopTracks) {
      if (tr.compositionIndex == ci && tr.elementIndex == ei && !tr.keyframes.empty()) {
        return true;
      }
    }
    return false;
  }

  double snapTime(double sec) const {
    if (!owner_->snapEnabled_) return sec;
    const double fps = static_cast<double>(std::max(15, owner_->targetFps_));
    return std::round(sec * fps) / fps;
  }

  void beginKeyDrag(double anchorGlobalSec, bool altStretch) {
    dragKeyOrigTimes_.clear();
    if (!owner_->project_ || !owner_->keySel_) return;
    double minT = std::numeric_limits<double>::max();
    double maxT = -1.0;
    for (const auto& ref : owner_->keySel_->selectedKeys) {
      if (ref.trackIdx < 0 || ref.trackIdx >= static_cast<int>(owner_->project_->desktopTracks.size())) continue;
      const auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(ref.trackIdx)];
      if (ref.keyIdx < 0 || ref.keyIdx >= static_cast<int>(tr.keyframes.size())) continue;
      const double t = tr.keyframes[static_cast<size_t>(ref.keyIdx)].timeSec;
      dragKeyOrigTimes_.push_back({ref.trackIdx, ref.keyIdx, t});
      minT = std::min(minT, t);
      maxT = std::max(maxT, t);
    }
    dragAnchorGlobal_ = anchorGlobalSec;
    if (altStretch && dragKeyOrigTimes_.size() >= 2 && (maxT - minT) > 1e-4) {
      const double localAnchor = anchorGlobalSec - compStartOffsetSec(activeCompIdx());
      if (std::abs(localAnchor - maxT) <= std::abs(localAnchor - minT)) {
        dragStretchAnchor_ = minT;
        dragStretchEdge_ = maxT;
      } else {
        dragStretchAnchor_ = maxT;
        dragStretchEdge_ = minT;
      }
      dragMode_ = DragMode::StretchKeys;
    } else {
      dragMode_ = DragMode::MoveKeys;
    }
  }

  void ensureWaveformCache(int pixelWidth, double viewStart, double viewEnd) {
    if (!owner_->audio_ || !owner_->audio_->hasTrack() || pixelWidth <= 4) {
      waveformCache_.clear();
      return;
    }
    const uint64_t rev = owner_->audio_->trackRevision();
    if (cachedRev_ == rev && cachedWidth_ == pixelWidth &&
        std::abs(cachedStart_ - viewStart) < 1e-6 &&
        std::abs(cachedEnd_ - viewEnd) < 1e-6 &&
        !waveformCache_.empty()) {
      return;
    }
    owner_->audio_->sampleWaveformPeaks(viewStart, viewEnd, pixelWidth, waveformCache_);
    cachedRev_ = rev;
    cachedWidth_ = pixelWidth;
    cachedStart_ = viewStart;
    cachedEnd_ = viewEnd;
  }

  void showContextMenu(const QPointF& pos, double globalTime) {
    if (!owner_->project_) return;
    QMenu menu(this);

    if (pos.y() <= kRulerHeight) {
      auto* addM = menu.addAction(QStringLiteral("Add Marker Here"));
      connect(addM, &QAction::triggered, this, [this, globalTime]() {
        auto r = iota::editor_core::edits::addTimelineMarker(*owner_->project_, globalTime);
        if (r.mutated) {
          Q_EMIT owner_->timelineMutated(false, QString::fromStdString(r.undoLabel), false);
          update();
        }
      });
      // Remove closest marker if near cursor
      int hitMarker = -1;
      double bestDist = 0.25;
      for (int i = 0; i < static_cast<int>(owner_->project_->metadata.markers.size()); ++i) {
        const double d = std::abs(owner_->project_->metadata.markers[static_cast<size_t>(i)].timeSec - globalTime);
        if (d < bestDist) {
          bestDist = d;
          hitMarker = i;
        }
      }
      if (hitMarker >= 0) {
        auto* rmM = menu.addAction(QStringLiteral("Remove Nearest Marker"));
        connect(rmM, &QAction::triggered, this, [this, hitMarker]() {
          auto& ms = owner_->project_->metadata.markers;
          if (hitMarker >= 0 && hitMarker < static_cast<int>(ms.size())) {
            ms.erase(ms.begin() + hitMarker);
            Q_EMIT owner_->timelineMutated(false, QStringLiteral("Remove Marker"), false);
            update();
          }
        });
      }
      menu.exec(mapToGlobal(pos.toPoint()));
      return;
    }

    auto applyEase = [this](iota::model::KeyframeEasing e) {
      if (!owner_->keySel_) return;
      auto r = iota::editor_core::edits::applyEasyEase(*owner_->project_, *owner_->keySel_, e);
      if (r.mutated) {
        Q_EMIT owner_->timelineMutated(false, QString::fromStdString(r.undoLabel), false);
        update();
      }
    };
    auto* easeMenu = menu.addMenu(QStringLiteral("Keyframe Interpolation"));
    easeMenu->addAction(QStringLiteral("Linear"), this, [applyEase]() { applyEase(iota::model::KeyframeEasing::Linear); });
    easeMenu->addAction(QStringLiteral("Hold"), this, [applyEase]() { applyEase(iota::model::KeyframeEasing::Hold); });
    easeMenu->addAction(QStringLiteral("Ease In"), this, [applyEase]() { applyEase(iota::model::KeyframeEasing::EaseIn); });
    easeMenu->addAction(QStringLiteral("Ease Out"), this, [applyEase]() { applyEase(iota::model::KeyframeEasing::EaseOut); });
    easeMenu->addAction(QStringLiteral("Easy Ease (F9)"), this, [applyEase]() { applyEase(iota::model::KeyframeEasing::EaseInOut); });

    menu.addSeparator();
    menu.addAction(QStringLiteral("Copy Keyframes"), this, [this]() {
      if (!owner_->keySel_ || !owner_->clipboard_) return;
      auto r = iota::editor_core::edits::copyKeyframes(*owner_->project_, *owner_->keySel_, *owner_->clipboard_);
      if (!r.statusMessage.empty()) Q_EMIT owner_->statusMessage(QString::fromStdString(r.statusMessage));
    });
    menu.addAction(QStringLiteral("Paste Keyframes"), this, [this]() {
      if (!owner_->keySel_ || !owner_->clipboard_ || !owner_->elemSel_) return;
      auto r = iota::editor_core::edits::pasteKeyframes(
          *owner_->project_, *owner_->elemSel_, *owner_->keySel_, *owner_->clipboard_,
          activeCompIdx(), owner_->globalTimeSec_, owner_->targetFps_);
      if (r.mutated) {
        Q_EMIT owner_->timelineMutated(false, QString::fromStdString(r.undoLabel), false);
        update();
      }
    });
    menu.addAction(QStringLiteral("Delete Keyframes"), this, [this]() {
      if (!owner_->keySel_) return;
      auto r = iota::editor_core::edits::deleteKeyframes(*owner_->project_, *owner_->keySel_);
      if (r.mutated) {
        Q_EMIT owner_->timelineMutated(false, QString::fromStdString(r.undoLabel), false);
        update();
      }
    });
    menu.addAction(QStringLiteral("Reverse Selected Keyframes"), this, [this]() {
      if (!owner_->keySel_ || owner_->keySel_->selectedKeys.empty()) return;
      const int tIdx = owner_->keySel_->selectedKeys.front().trackIdx;
      std::vector<int> kIdxs;
      for (const auto& ref : owner_->keySel_->selectedKeys) {
        if (ref.trackIdx == tIdx) kIdxs.push_back(ref.keyIdx);
      }
      if (tIdx >= 0 && tIdx < static_cast<int>(owner_->project_->desktopTracks.size()) &&
          iota::model::reverseKeyframesInPlace(owner_->project_->desktopTracks[static_cast<size_t>(tIdx)], kIdxs)) {
        Q_EMIT owner_->timelineMutated(false, QStringLiteral("Reverse Keyframes"), false);
        update();
      }
    });
    menu.exec(mapToGlobal(pos.toPoint()));
  }

  TimelineWidget* owner_ = nullptr;
  DragMode dragMode_ = DragMode::None;
  QPointF dragStartPos_;
  QPointF dragCurPos_;
  double dragStartView_ = 0.0;
  double dragAnchorGlobal_ = 0.0;
  double dragStretchAnchor_ = 0.0;
  double dragStretchEdge_ = 0.0;
  double dragSlipLastDelta_ = 0.0;
  int dragClipCompIdx_ = -1;
  int dragClipElemIdx_ = -1;
  float dragClipOrigIn_ = 0.0f;
  float dragClipOrigOut_ = -1.0f;
  std::vector<OrigKeyTime> dragKeyOrigTimes_;

  std::vector<iota::audio::WaveformBin> waveformCache_;
  uint64_t cachedRev_ = 0;
  int cachedWidth_ = 0;
  double cachedStart_ = -1.0;
  double cachedEnd_ = -1.0;
};

TimelineWidget::TimelineWidget(iota::model::Project* project,
                               iota::audio::AudioEngine* audio,
                               iota::editor_core::ElementSelection* elemSelection,
                               iota::editor_core::KeyframeSelection* keySelection,
                               iota::editor_core::ClipboardService* clipboard,
                               QWidget* parent)
    : QWidget(parent),
      project_(project),
      audio_(audio),
      elemSel_(elemSelection),
      keySel_(keySelection),
      clipboard_(clipboard) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(0, 0, 0, 0);
  root->setSpacing(0);

  // Top bar: composition tabs + timeline tools
  auto* topBar = new QHBoxLayout();
  topBar->setContentsMargins(4, 2, 4, 2);
  topBar->setSpacing(4);

  compTabs_ = new QTabBar(this);
  compTabs_->setExpanding(false);
  connect(compTabs_, &QTabBar::currentChanged, this, [this](int idx) {
    if (updatingUi_ || idx < 0) return;
    if (elemSel_) elemSel_->selectComposition(idx);
    Q_EMIT activeCompositionChanged(idx);
    syncScrollBars();
    canvas_->update();
  });
  topBar->addWidget(compTabs_, 1);

  snapCheck_ = new QCheckBox(QStringLiteral("Snap"), this);
  snapCheck_->setChecked(snapEnabled_);
  connect(snapCheck_, &QCheckBox::toggled, this, [this](bool on) { snapEnabled_ = on; });
  topBar->addWidget(snapCheck_);

  auto addToolBtn = [&](const QString& label, const QString& tip, auto fn) {
    auto* b = new QPushButton(label, this);
    b->setToolTip(tip);
    b->setFixedHeight(22);
    connect(b, &QPushButton::clicked, this, fn);
    topBar->addWidget(b);
  };
  addToolBtn(QStringLiteral("-"), QStringLiteral("Zoom out"), [this]() {
    viewDurationSec_ = std::clamp(viewDurationSec_ * 1.4, 0.5, std::max(4.0, canvas_->totalDurationSec() * 1.5));
    syncScrollBars();
    canvas_->update();
  });
  addToolBtn(QStringLiteral("+"), QStringLiteral("Zoom in"), [this]() {
    viewDurationSec_ = std::clamp(viewDurationSec_ * 0.7, 0.5, std::max(4.0, canvas_->totalDurationSec() * 1.5));
    syncScrollBars();
    canvas_->update();
  });
  addToolBtn(QStringLiteral("Fit"), QStringLiteral("Fit full duration"), [this]() { zoomToFit(); });
  addToolBtn(QStringLiteral("[B"), QStringLiteral("Set work area start (B)"), [this]() {
    Q_EMIT requestCommand(QString::fromLatin1(iota::editor_core::cmd::kTimelineSetWorkAreaStart.data(),
                                              iota::editor_core::cmd::kTimelineSetWorkAreaStart.size()));
  });
  addToolBtn(QStringLiteral("N]"), QStringLiteral("Set work area end (N)"), [this]() {
    Q_EMIT requestCommand(QString::fromLatin1(iota::editor_core::cmd::kTimelineSetWorkAreaEnd.data(),
                                              iota::editor_core::cmd::kTimelineSetWorkAreaEnd.size()));
  });

  loopCheck_ = new QCheckBox(QStringLiteral("Loop"), this);
  loopCheck_->setChecked(true);
  connect(loopCheck_, &QCheckBox::toggled, this, [this](bool on) {
    if (updatingUi_ || !project_) return;
    project_->metadata.workAreaLoop = on;
    Q_EMIT timelineMutated(false, QStringLiteral("Toggle Work Area Loop"), false);
  });
  topBar->addWidget(loopCheck_);

  addToolBtn(QStringLiteral("+M"), QStringLiteral("Add marker (*)"), [this]() {
    Q_EMIT requestCommand(QString::fromLatin1(iota::editor_core::cmd::kTimelineAddMarker.data(),
                                              iota::editor_core::cmd::kTimelineAddMarker.size()));
  });
  addToolBtn(QStringLiteral("F9"), QStringLiteral("Easy Ease selected keyframes"), [this]() {
    Q_EMIT requestCommand(QString::fromLatin1(iota::editor_core::cmd::kTimelineEasyEase.data(),
                                              iota::editor_core::cmd::kTimelineEasyEase.size()));
  });
  addToolBtn(QStringLiteral("Split"), QStringLiteral("Split selected layer(s) (Ctrl+Shift+D)"), [this]() {
    Q_EMIT requestCommand(QString::fromLatin1(iota::editor_core::cmd::kEditSplitLayer.data(),
                                              iota::editor_core::cmd::kEditSplitLayer.size()));
  });
  root->addLayout(topBar);

  // Canvas + scrollbars grid
  auto* grid = new QGridLayout();
  grid->setContentsMargins(0, 0, 0, 0);
  grid->setSpacing(0);
  canvas_ = new TimelineCanvas(this);
  vScroll_ = new QScrollBar(Qt::Vertical, this);
  hScroll_ = new QScrollBar(Qt::Horizontal, this);

  connect(vScroll_, &QScrollBar::valueChanged, this, [this](int val) {
    if (updatingUi_) return;
    scrollY_ = val;
    canvas_->update();
  });
  connect(hScroll_, &QScrollBar::valueChanged, this, [this](int val) {
    if (updatingUi_) return;
    viewStartSec_ = val / 100.0;
    canvas_->update();
  });

  grid->addWidget(canvas_, 0, 0);
  grid->addWidget(vScroll_, 0, 1);
  grid->addWidget(hScroll_, 1, 0);
  root->addLayout(grid, 1);

  refreshFromProject();
}

void TimelineWidget::setProject(iota::model::Project* project) {
  project_ = project;
  refreshFromProject();
}

void TimelineWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  canvas_->update();
}

void TimelineWidget::setPlaybackState(double globalTimeSec, int targetFps) {
  targetFps_ = std::clamp(targetFps, 15, 120);
  if (std::abs(globalTimeSec_ - globalTimeSec) > 1e-4) {
    globalTimeSec_ = std::max(0.0, globalTimeSec);
    canvas_->update();
  }
}

bool TimelineWidget::hasTimelineFocus() const noexcept {
  return canvas_ && (canvas_->hasFocus() || isAncestorOf(QWidget::focusWidget()));
}

void TimelineWidget::renderCanvasTo(QPaintDevice& target) {
  QPainter p(&target);
  canvas_->paintInto(p, target.width(), target.height());
}

void TimelineWidget::zoomToFit() {
  viewStartSec_ = 0.0;
  viewDurationSec_ = std::max(2.0, canvas_->totalDurationSec());
  syncScrollBars();
  canvas_->update();
}

void TimelineWidget::rebuildCompTabs() {
  updatingUi_ = true;
  while (compTabs_->count() > 0) compTabs_->removeTab(0);
  if (project_) {
    for (const auto& c : project_->compositions) {
      compTabs_->addTab(QString::fromStdString(c.displayName));
    }
    const int ci = elemSel_ ? elemSel_->primaryCompIdx : 0;
    if (ci >= 0 && ci < compTabs_->count()) {
      compTabs_->setCurrentIndex(ci);
    }
    loopCheck_->setChecked(project_->metadata.workAreaLoop);
  }
  updatingUi_ = false;
}

void TimelineWidget::syncScrollBars() {
  updatingUi_ = true;
  const double totalDur = canvas_->totalDurationSec();
  const int maxH = std::max(0, static_cast<int>(std::round((totalDur - viewDurationSec_) * 100.0)));
  hScroll_->setRange(0, maxH);
  hScroll_->setPageStep(std::max(10, static_cast<int>(std::round(viewDurationSec_ * 100.0))));
  hScroll_->setValue(std::clamp(static_cast<int>(std::round(viewStartSec_ * 100.0)), 0, maxH));

  const int maxV = std::max(0, static_cast<int>(std::ceil(canvas_->contentHeight() - canvas_->height())));
  vScroll_->setRange(0, maxV);
  vScroll_->setPageStep(std::max(24, canvas_->height()));
  scrollY_ = std::clamp(scrollY_, 0, maxV);
  vScroll_->setValue(scrollY_);
  updatingUi_ = false;
}

void TimelineWidget::refreshFromProject() {
  rebuildCompTabs();
  syncScrollBars();
  canvas_->update();
}

}  // namespace iota::studio_qt
