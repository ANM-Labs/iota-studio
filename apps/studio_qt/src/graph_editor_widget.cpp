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

#include "graph_editor_widget.hpp"

#include "iota/editor_core/edit_commands.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintDevice>
#include <QPolygonF>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace iota::studio_qt {

namespace {

constexpr std::array<QColor, 6> kTrackColorsDark = {
    QColor(75, 205, 250),
    QColor(250, 175, 65),
    QColor(185, 130, 255),
    QColor(95, 225, 145),
    QColor(245, 105, 140),
    QColor(130, 195, 255),
};

constexpr std::array<QColor, 6> kTrackColorsLight = {
    QColor(16, 128, 196),
    QColor(204, 124, 12),
    QColor(128, 68, 206),
    QColor(24, 152, 86),
    QColor(196, 48, 86),
    QColor(36, 104, 210),
};

QColor trackColorForIndex(int ti, bool isDark) {
  const auto& pal = isDark ? kTrackColorsDark : kTrackColorsLight;
  return pal[static_cast<size_t>(std::max(0, ti)) % pal.size()];
}

float evalCubicBezier1D(float u, float p0, float p1, float p2, float p3) noexcept {
  const float inv = 1.0f - u;
  return inv * inv * inv * p0 + 3.0f * inv * inv * u * p1 + 3.0f * inv * u * u * p2 + u * u * u * p3;
}

float chooseNiceStep(float span, float pixelSpan, float targetPx = 42.0f) noexcept {
  const float targetSteps = std::max(2.0f, pixelSpan / targetPx);
  const float rawStep = std::max(1e-5f, span / targetSteps);
  const float pow10 = std::pow(10.0f, std::floor(std::log10(rawStep)));
  const float norm = rawStep / pow10;
  float nice = 1.0f;
  if (norm > 5.0f) nice = 10.0f;
  else if (norm > 2.0f) nice = 5.0f;
  else if (norm > 1.0f) nice = 2.0f;
  return std::max(1e-5f, nice * pow10);
}

bool isTrackGraphInterpolated(const iota::model::KeyframeTrack& tr) noexcept {
  return tr.valueType != iota::model::KeyframeValueType::Bool &&
         tr.valueType != iota::model::KeyframeValueType::String;
}

bool isTrack1DValueEditable(const iota::model::KeyframeTrack& tr) noexcept {
  return tr.valueType == iota::model::KeyframeValueType::Float ||
         tr.valueType == iota::model::KeyframeValueType::Int;
}

float keyframeScalarValue(const iota::model::KeyframeTrack& tr, int keyIdx, int comp = 0) noexcept {
  const auto& v = tr.keyframes[static_cast<size_t>(keyIdx)].value;
  switch (tr.valueType) {
    case iota::model::KeyframeValueType::Int:
      if (const auto* iv = std::get_if<int64_t>(&v)) return static_cast<float>(*iv);
      return 0.0f;
    case iota::model::KeyframeValueType::Vec2:
      if (const auto* v2 = std::get_if<iota::core::Vec2>(&v)) return (comp == 1) ? v2->y : v2->x;
      return 0.0f;
    case iota::model::KeyframeValueType::Vec3:
      if (const auto* v3 = std::get_if<iota::core::Vec3>(&v)) {
        if (comp == 2) return v3->z;
        return (comp == 1) ? v3->y : v3->x;
      }
      return 0.0f;
    case iota::model::KeyframeValueType::Quat:
      if (const auto* q = std::get_if<iota::core::Quat>(&v)) {
        const auto ypr = q->toEulerYprDeg();
        if (comp == 2) return ypr.z;
        return (comp == 1) ? ypr.y : ypr.x;
      }
      return 0.0f;
    case iota::model::KeyframeValueType::Bool:
      if (const auto* bv = std::get_if<bool>(&v)) return *bv ? 1.0f : 0.0f;
      return 0.0f;
    case iota::model::KeyframeValueType::Float:
    default:
      if (const auto* fv = std::get_if<float>(&v)) return *fv;
      return 0.0f;
  }
}

void setKeyframeScalarValue(iota::model::KeyframeTrack& tr, int keyIdx, float val) noexcept {
  auto& kf = tr.keyframes[static_cast<size_t>(keyIdx)];
  switch (tr.valueType) {
    case iota::model::KeyframeValueType::Int:
      kf.value = static_cast<int64_t>(std::llround(static_cast<double>(val)));
      break;
    case iota::model::KeyframeValueType::Bool:
      kf.value = (val >= 0.5f);
      break;
    case iota::model::KeyframeValueType::Float:
    default:
      kf.value = val;
      break;
  }
}

void getKeySpeedDisplayPair(const iota::model::KeyframeTrack& tr,
                            int keyIdx,
                            float& outInSpeed,
                            float& outOutSpeed) noexcept {
  const int n = static_cast<int>(tr.keyframes.size());
  const auto& kf = tr.keyframes[static_cast<size_t>(keyIdx)];
  if (kf.hasTangents) {
    outInSpeed = kf.inSpeed;
    outOutSpeed = kf.outSpeed;
    return;
  }
  outInSpeed = (keyIdx > 0) ? iota::model::evaluateKeyframeTrackSpeed(tr, kf.timeSec - 1e-4) : 0.0f;
  outOutSpeed = (keyIdx + 1 < n) ? iota::model::evaluateKeyframeTrackSpeed(tr, kf.timeSec + 1e-4) : 0.0f;
}

void seedTangentsIfNeeded(iota::model::KeyframeTrack& tr, int keyIdx) noexcept {
  auto& kf = tr.keyframes[static_cast<size_t>(keyIdx)];
  if (kf.hasTangents) return;
  float inSpd = 0.0f;
  float outSpd = 0.0f;
  getKeySpeedDisplayPair(tr, keyIdx, inSpd, outSpd);
  kf.inSpeed = inSpd;
  kf.outSpeed = outSpd;
  kf.inInfluence = 1.0f / 3.0f;
  kf.outInfluence = 1.0f / 3.0f;
  kf.hasTangents = true;
  kf.easing = iota::model::KeyframeEasing::CubicBezier;
  kf.tangentMode = (std::abs(inSpd - outSpd) < 1e-3f)
                       ? iota::model::KeyframeTangentMode::Continuous
                       : iota::model::KeyframeTangentMode::Broken;
}

void drawKeyGlyph(QPainter& p,
                  const QPointF& c,
                  double r,
                  iota::model::KeyframeEasing easing,
                  const QColor& fill,
                  const QColor& edge) {
  p.setBrush(fill);
  p.setPen(QPen(edge, 1.3));
  switch (easing) {
    case iota::model::KeyframeEasing::Hold:
      p.drawRect(QRectF(c.x() - r * 0.85, c.y() - r * 0.85, r * 1.7, r * 1.7));
      break;
    case iota::model::KeyframeEasing::EaseInOut:
    case iota::model::KeyframeEasing::EaseIn:
    case iota::model::KeyframeEasing::EaseOut: {
      QPolygonF poly;
      poly << QPointF(c.x() - r * 0.9, c.y() - r)
           << QPointF(c.x() + r * 0.9, c.y() - r)
           << QPointF(c.x() + r * 0.28, c.y())
           << QPointF(c.x() + r * 0.9, c.y() + r)
           << QPointF(c.x() - r * 0.9, c.y() + r)
           << QPointF(c.x() - r * 0.28, c.y());
      p.drawPolygon(poly);
      break;
    }
    case iota::model::KeyframeEasing::CubicBezier:
      p.drawEllipse(c, r * 0.88, r * 0.88);
      break;
    case iota::model::KeyframeEasing::Linear:
    default: {
      QPolygonF diamond;
      diamond << QPointF(c.x(), c.y() - r)
              << QPointF(c.x() + r, c.y())
              << QPointF(c.x(), c.y() + r)
              << QPointF(c.x() - r, c.y());
      p.drawPolygon(diamond);
      break;
    }
  }
}

void resortTrackKeepingSelection(iota::model::Project& project,
                                 iota::editor_core::KeyframeSelection* ksel,
                                 int ti,
                                 int& dragKeyIdx) {
  if (ti < 0 || ti >= static_cast<int>(project.desktopTracks.size())) return;
  auto& kfs = project.desktopTracks[static_cast<size_t>(ti)].keyframes;
  const int n = static_cast<int>(kfs.size());
  if (n <= 1) return;
  bool sorted = true;
  for (int i = 1; i < n; ++i) {
    if (kfs[static_cast<size_t>(i)].timeSec < kfs[static_cast<size_t>(i - 1)].timeSec) {
      sorted = false;
      break;
    }
  }
  if (sorted) return;
  std::vector<int> perm(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) perm[static_cast<size_t>(i)] = i;
  std::stable_sort(perm.begin(), perm.end(), [&](int a, int b) {
    return kfs[static_cast<size_t>(a)].timeSec < kfs[static_cast<size_t>(b)].timeSec;
  });
  std::vector<iota::model::Keyframe> out;
  out.reserve(static_cast<size_t>(n));
  std::vector<int> inv(static_cast<size_t>(n), 0);
  for (int ni = 0; ni < n; ++ni) {
    out.push_back(std::move(kfs[static_cast<size_t>(perm[static_cast<size_t>(ni)])]));
    inv[static_cast<size_t>(perm[static_cast<size_t>(ni)])] = ni;
  }
  kfs = std::move(out);
  if (ksel) {
    for (auto& s : ksel->selectedKeys) {
      if (s.trackIdx == ti && s.keyIdx >= 0 && s.keyIdx < n) {
        s.keyIdx = inv[static_cast<size_t>(s.keyIdx)];
      }
    }
    ksel->syncPrimaryKeyFromSelection();
  }
  if (dragKeyIdx >= 0 && dragKeyIdx < n) {
    dragKeyIdx = inv[static_cast<size_t>(dragKeyIdx)];
  }
}

}  // namespace

class GraphEditorCanvas : public QWidget {
 public:
  explicit GraphEditorCanvas(GraphEditorWidget* owner) : QWidget(owner), owner_(owner) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumHeight(140);
  }

  void paintTo(QPainter& p, const QRect& bounds) {
    const auto& tok = owner_->tokens_;
    p.fillRect(bounds, tok.canvasBg);

    const int leftGutter = 58;
    const int topRuler = 20;
    const QRect plotRect(bounds.left() + leftGutter, bounds.top() + topRuler,
                         std::max(40, bounds.width() - leftGutter - 10),
                         std::max(40, bounds.height() - topRuler - 14));

    const auto visible = owner_->visibleTrackIndices();
    if (owner_->autoFitY_) {
      computeYBounds(visible);
    }
    const double t0 = owner_->viewStartSec_;
    const double tSpan = std::max(0.05, owner_->viewDurationSec_);
    const float yMin = owner_->yMin_;
    const float yMax = std::max(yMin + 1e-4f, owner_->yMax_);
    const float ySpan = yMax - yMin;

    auto secToX = [&](double s) -> double {
      return plotRect.left() + ((s - t0) / tSpan) * plotRect.width();
    };
    auto valToY = [&](float v) -> double {
      return plotRect.bottom() - ((v - yMin) / ySpan) * plotRect.height();
    };

    // Ruler background
    p.fillRect(QRect(bounds.left(), bounds.top(), bounds.width(), topRuler), tok.rulerBg);
    p.fillRect(QRect(bounds.left(), bounds.top() + topRuler, leftGutter, bounds.height() - topRuler), tok.panelBg);

    // Horizontal Y grid
    const float yStep = chooseNiceStep(ySpan, static_cast<float>(plotRect.height()), 38.0f);
    const float yStart = std::floor(yMin / yStep) * yStep;
    QFont f = p.font();
    f.setPointSizeF(std::max(7.5, f.pointSizeF() - 1.0));
    p.setFont(f);

    for (float yv = yStart; yv <= yMax + yStep * 0.5f; yv += yStep) {
      const double py = valToY(yv);
      if (py < plotRect.top() - 2 || py > plotRect.bottom() + 2) continue;
      const bool isZero = std::abs(yv) < yStep * 1e-3f;
      p.setPen(QPen(isZero ? tok.borderStrong : tok.borderSubtle, isZero ? 1.2 : 0.7));
      p.drawLine(QPointF(plotRect.left(), py), QPointF(plotRect.right(), py));
      p.setPen(tok.textMuted);
      char buf[32]{};
      std::snprintf(buf, sizeof(buf), "%.3g", static_cast<double>(yv));
      p.drawText(QRectF(bounds.left() + 4, py - 8, leftGutter - 10, 16),
                 Qt::AlignRight | Qt::AlignVCenter, QString::fromLatin1(buf));
    }

    // Vertical time grid
    const float tStep = chooseNiceStep(static_cast<float>(tSpan), static_cast<float>(plotRect.width()), 70.0f);
    const double tStart = std::floor(t0 / tStep) * tStep;
    for (double tv = tStart; tv <= t0 + tSpan + tStep * 0.5; tv += tStep) {
      if (tv < 0.0) continue;
      const double px = secToX(tv);
      if (px < plotRect.left() - 2 || px > plotRect.right() + 2) continue;
      p.setPen(QPen(tok.borderSubtle, 0.7));
      p.drawLine(QPointF(px, plotRect.top()), QPointF(px, plotRect.bottom()));
      p.setPen(tok.textSecondary);
      char buf[32]{};
      std::snprintf(buf, sizeof(buf), "%.2fs", tv);
      p.drawText(QRectF(px - 24, bounds.top() + 2, 48, topRuler - 4),
                 Qt::AlignCenter, QString::fromLatin1(buf));
    }

    // Plot border
    p.setPen(QPen(tok.borderSubtle, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(plotRect);

    p.save();
    p.setClipRect(plotRect.adjusted(-8, -8, 8, 8));

    if (!owner_->project_ || visible.empty()) {
      p.setPen(tok.textMuted);
      p.drawText(plotRect, Qt::AlignCenter,
                 QStringLiteral("No keyframe tracks selected.\nArm a property stopwatch in the Inspector or select a keyframed layer."));
      p.restore();
      return;
    }

    const auto& tracks = owner_->project_->desktopTracks;
    for (int ti : visible) {
      if (ti < 0 || ti >= static_cast<int>(tracks.size())) continue;
      const auto& tr = tracks[static_cast<size_t>(ti)];
      if (!isTrackGraphInterpolated(tr) || tr.keyframes.empty()) continue;
      const QColor col = trackColorForIndex(ti, tok.isDark);
      const int n = static_cast<int>(tr.keyframes.size());

      if (owner_->mode_ == GraphEditorWidget::GraphMode::Value) {
        const int maxComp = (tr.valueType == iota::model::KeyframeValueType::Vec2) ? 2 : 1;
        for (int comp = 0; comp < maxComp; ++comp) {
          QColor c = col;
          if (comp == 1) c = c.lighter(125);
          QPainterPath path;
          bool started = false;
          for (int s = 0; s + 1 < n; ++s) {
            iota::model::KeyframeSegmentBezier seg;
            if (!iota::model::getSegmentCubicBezier(tr, s, seg, comp)) continue;
            const QPointF p0(secToX(seg.t0), valToY(seg.v0));
            const QPointF p3(secToX(seg.t1), valToY(seg.v1));
            if (!started) {
              path.moveTo(p0);
              started = true;
            }
            if (seg.isHold) {
              path.lineTo(QPointF(p3.x(), p0.y()));
              path.lineTo(p3);
            } else {
              const double dt = seg.t1 - seg.t0;
              const QPointF p1(secToX(seg.t0 + dt * seg.x1), valToY(seg.p1v));
              const QPointF p2(secToX(seg.t0 + dt * seg.x2), valToY(seg.p2v));
              path.cubicTo(p1, p2, p3);
            }
          }
          if (started) {
            p.setPen(QPen(c, 2.0));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
          }

          // Nodes & tangent handles for primary component
          if (comp == 0) {
            for (int ki = 0; ki < n; ++ki) {
              const auto& kf = tr.keyframes[static_cast<size_t>(ki)];
              const bool sel = owner_->keySel_ && owner_->keySel_->isKeySelected(ti, ki);
              const QPointF np(secToX(kf.timeSec), valToY(keyframeScalarValue(tr, ki, 0)));

              if (sel) {
                // Draw outgoing handle
                if (ki + 1 < n) {
                  iota::model::KeyframeSegmentBezier seg;
                  if (iota::model::getSegmentCubicBezier(tr, ki, seg, 0) && !seg.isHold) {
                    const double dt = seg.t1 - seg.t0;
                    const QPointF hp(secToX(seg.t0 + dt * seg.x1), valToY(seg.p1v));
                    p.setPen(QPen(tok.keyframeSelectedColor, 1.2));
                    p.drawLine(np, hp);
                    p.setBrush(tok.keyframeSelectedColor);
                    p.drawEllipse(hp, 4.0, 4.0);
                  }
                }
                // Draw incoming handle
                if (ki > 0) {
                  iota::model::KeyframeSegmentBezier seg;
                  if (iota::model::getSegmentCubicBezier(tr, ki - 1, seg, 0) && !seg.isHold) {
                    const double dt = seg.t1 - seg.t0;
                    const QPointF hp(secToX(seg.t0 + dt * seg.x2), valToY(seg.p2v));
                    p.setPen(QPen(tok.keyframeSelectedColor, 1.2));
                    p.drawLine(np, hp);
                    p.setBrush(tok.keyframeSelectedColor);
                    p.drawEllipse(hp, 4.0, 4.0);
                  }
                }
              }

              drawKeyGlyph(p, np, sel ? 6.0 : 5.0, kf.easing,
                           sel ? tok.keyframeSelectedColor : col,
                           sel ? QColor(255, 255, 255) : tok.canvasBg);
            }
          }
        }
      } else {
        // Speed Graph mode
        QPainterPath path;
        bool started = false;
        for (int s = 0; s + 1 < n; ++s) {
          const double st0 = tr.keyframes[static_cast<size_t>(s)].timeSec;
          const double st1 = tr.keyframes[static_cast<size_t>(s + 1)].timeSec;
          const double dt = st1 - st0;
          if (dt <= 1e-9) continue;
          constexpr int kSteps = 28;
          for (int k = 0; k <= kSteps; ++k) {
            const double t = st0 + dt * (static_cast<double>(k) / kSteps);
            const float spd = iota::model::evaluateKeyframeTrackSpeed(tr, t);
            const QPointF pt(secToX(t), valToY(spd));
            if (!started) {
              path.moveTo(pt);
              started = true;
            } else {
              path.lineTo(pt);
            }
          }
        }
        if (started) {
          p.setPen(QPen(col, 2.0));
          p.setBrush(Qt::NoBrush);
          p.drawPath(path);
        }
        for (int ki = 0; ki < n; ++ki) {
          const auto& kf = tr.keyframes[static_cast<size_t>(ki)];
          const bool sel = owner_->keySel_ && owner_->keySel_->isKeySelected(ti, ki);
          float inSpd = 0.0f;
          float outSpd = 0.0f;
          getKeySpeedDisplayPair(tr, ki, inSpd, outSpd);
          const float avgSpd = (ki == 0) ? outSpd : (ki + 1 == n ? inSpd : 0.5f * (inSpd + outSpd));
          const QPointF np(secToX(kf.timeSec), valToY(avgSpd));
          drawKeyGlyph(p, np, sel ? 6.0 : 5.0, kf.easing,
                       sel ? tok.keyframeSelectedColor : col,
                       sel ? QColor(255, 255, 255) : tok.canvasBg);
        }
      }
    }

    // Playhead cursor
    const double localPlaySec = owner_->globalTimeSec_ - owner_->activeCompStartSec();
    const double phx = secToX(localPlaySec);
    if (phx >= plotRect.left() && phx <= plotRect.right()) {
      p.setPen(QPen(tok.playheadColor, 1.5));
      p.drawLine(QPointF(phx, plotRect.top()), QPointF(phx, plotRect.bottom()));
    }

    // Mode legend top-right inside plot
    p.setPen(tok.textSecondary);
    const QString legend = QStringLiteral("%1 Graph · %2 track(s)")
                               .arg(owner_->mode_ == GraphEditorWidget::GraphMode::Value ? QStringLiteral("Value")
                                                                                         : QStringLiteral("Speed"))
                               .arg(visible.size());
    p.drawText(plotRect.adjusted(6, 4, -8, -4), Qt::AlignTop | Qt::AlignRight, legend);

    p.restore();
  }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    paintTo(p, rect());
  }

  void mousePressEvent(QMouseEvent* ev) override {
    if (!owner_->project_ || ev->button() != Qt::LeftButton) return;
    const QRect plot = plotRect();
    const QPointF pos = ev->position();

    // Ruler scrub
    if (pos.y() < plot.top()) {
      scrubPlayhead(pos.x());
      dragKind_ = DragKind::Scrub;
      return;
    }

    const auto visible = owner_->visibleTrackIndices();
    const auto& tracks = owner_->project_->desktopTracks;

    // 1. Check tangent handles of selected keys (Value mode only)
    if (owner_->mode_ == GraphEditorWidget::GraphMode::Value && owner_->keySel_) {
      for (int ti : visible) {
        if (ti < 0 || ti >= static_cast<int>(tracks.size())) continue;
        const auto& tr = tracks[static_cast<size_t>(ti)];
        const int n = static_cast<int>(tr.keyframes.size());
        for (int ki = 0; ki < n; ++ki) {
          if (!owner_->keySel_->isKeySelected(ti, ki)) continue;
          if (ki + 1 < n) {
            iota::model::KeyframeSegmentBezier seg;
            if (iota::model::getSegmentCubicBezier(tr, ki, seg, 0) && !seg.isHold) {
              const double dt = seg.t1 - seg.t0;
              const QPointF hp(secToX(seg.t0 + dt * seg.x1), valToY(seg.p1v));
              if (QLineF(pos, hp).length() <= 9.0) {
                dragKind_ = DragKind::HandleOut;
                dragTrackIdx_ = ti;
                dragKeyIdx_ = ki;
                dragMutated_ = false;
                return;
              }
            }
          }
          if (ki > 0) {
            iota::model::KeyframeSegmentBezier seg;
            if (iota::model::getSegmentCubicBezier(tr, ki - 1, seg, 0) && !seg.isHold) {
              const double dt = seg.t1 - seg.t0;
              const QPointF hp(secToX(seg.t0 + dt * seg.x2), valToY(seg.p2v));
              if (QLineF(pos, hp).length() <= 9.0) {
                dragKind_ = DragKind::HandleIn;
                dragTrackIdx_ = ti;
                dragKeyIdx_ = ki;
                dragMutated_ = false;
                return;
              }
            }
          }
        }
      }
    }

    // 2. Check keyframe nodes
    for (int ti : visible) {
      if (ti < 0 || ti >= static_cast<int>(tracks.size())) continue;
      const auto& tr = tracks[static_cast<size_t>(ti)];
      const int n = static_cast<int>(tr.keyframes.size());
      for (int ki = 0; ki < n; ++ki) {
        const auto& kf = tr.keyframes[static_cast<size_t>(ki)];
        float yVal = 0.0f;
        if (owner_->mode_ == GraphEditorWidget::GraphMode::Value) {
          yVal = keyframeScalarValue(tr, ki, 0);
        } else {
          float inSpd = 0.0f;
          float outSpd = 0.0f;
          getKeySpeedDisplayPair(tr, ki, inSpd, outSpd);
          yVal = (ki == 0) ? outSpd : (ki + 1 == n ? inSpd : 0.5f * (inSpd + outSpd));
        }
        const QPointF np(secToX(kf.timeSec), valToY(yVal));
        if (QLineF(pos, np).length() <= 9.0) {
          if (owner_->keySel_) {
            owner_->keySel_->selectSingleKey(ti, ki);
            Q_EMIT owner_->selectionChanged();
          }
          dragKind_ = DragKind::Node;
          dragTrackIdx_ = ti;
          dragKeyIdx_ = ki;
          dragMutated_ = false;
          update();
          return;
        }
      }
    }

    // 3. Pan background on click-drag
    dragKind_ = DragKind::Pan;
    panStartX_ = pos.x();
    panStartViewSec_ = owner_->viewStartSec_;
    if (owner_->keySel_ && !(ev->modifiers() & Qt::ShiftModifier)) {
      owner_->keySel_->clearKeySelection();
      Q_EMIT owner_->selectionChanged();
      update();
    }
  }

  void mouseMoveEvent(QMouseEvent* ev) override {
    if (!owner_->project_ || dragKind_ == DragKind::None) return;
    const QPointF pos = ev->position();

    if (dragKind_ == DragKind::Scrub) {
      scrubPlayhead(pos.x());
      return;
    }
    if (dragKind_ == DragKind::Pan) {
      const QRect plot = plotRect();
      const double dx = pos.x() - panStartX_;
      const double dSec = (dx / std::max(1, plot.width())) * owner_->viewDurationSec_;
      owner_->viewStartSec_ = std::max(0.0, panStartViewSec_ - dSec);
      update();
      return;
    }

    if (dragTrackIdx_ < 0 || dragTrackIdx_ >= static_cast<int>(owner_->project_->desktopTracks.size())) return;
    auto& tr = owner_->project_->desktopTracks[static_cast<size_t>(dragTrackIdx_)];
    if (dragKeyIdx_ < 0 || dragKeyIdx_ >= static_cast<int>(tr.keyframes.size())) return;
    auto& kf = tr.keyframes[static_cast<size_t>(dragKeyIdx_)];

    if (dragKind_ == DragKind::Node) {
      double newTime = std::max(0.0, xToSec(pos.x()));
      if (owner_->targetFps_ > 0 && !(ev->modifiers() & Qt::AltModifier)) {
        newTime = std::round(newTime * owner_->targetFps_) / owner_->targetFps_;
      }
      kf.timeSec = newTime;
      if (owner_->mode_ == GraphEditorWidget::GraphMode::Value && isTrack1DValueEditable(tr)) {
        setKeyframeScalarValue(tr, dragKeyIdx_, yToVal(pos.y()));
      } else if (owner_->mode_ == GraphEditorWidget::GraphMode::Speed) {
        seedTangentsIfNeeded(tr, dragKeyIdx_);
        const float spd = yToVal(pos.y());
        kf.inSpeed = spd;
        kf.outSpeed = spd;
        kf.tangentMode = iota::model::KeyframeTangentMode::Continuous;
      }
      resortTrackKeepingSelection(*owner_->project_, owner_->keySel_, dragTrackIdx_, dragKeyIdx_);
      dragMutated_ = true;
      Q_EMIT owner_->graphMutated(true, QStringLiteral("Edit Keyframe"));
      update();
      return;
    }

    const bool broken = (ev->modifiers() & Qt::AltModifier);
    if (dragKind_ == DragKind::HandleOut && dragKeyIdx_ + 1 < static_cast<int>(tr.keyframes.size())) {
      seedTangentsIfNeeded(tr, dragKeyIdx_);
      const auto& nextKf = tr.keyframes[static_cast<size_t>(dragKeyIdx_ + 1)];
      const double dt = std::max(1e-4, nextKf.timeSec - kf.timeSec);
      const float inf = std::clamp(static_cast<float>((xToSec(pos.x()) - kf.timeSec) / dt), 0.01f, 1.0f);
      const float v0 = keyframeScalarValue(tr, dragKeyIdx_, 0);
      const float pv = yToVal(pos.y());
      const float slope = (pv - v0) / std::max(1e-4f, static_cast<float>(dt * inf));
      kf.outInfluence = inf;
      kf.outSpeed = slope;
      if (broken) {
        kf.tangentMode = iota::model::KeyframeTangentMode::Broken;
      } else {
        kf.inSpeed = slope;
        kf.tangentMode = iota::model::KeyframeTangentMode::Continuous;
      }
      dragMutated_ = true;
      Q_EMIT owner_->graphMutated(true, QStringLiteral("Adjust Tangent"));
      update();
      return;
    }

    if (dragKind_ == DragKind::HandleIn && dragKeyIdx_ > 0) {
      seedTangentsIfNeeded(tr, dragKeyIdx_);
      const auto& prevKf = tr.keyframes[static_cast<size_t>(dragKeyIdx_ - 1)];
      const double dt = std::max(1e-4, kf.timeSec - prevKf.timeSec);
      const float inf = std::clamp(static_cast<float>((kf.timeSec - xToSec(pos.x())) / dt), 0.01f, 1.0f);
      const float v1 = keyframeScalarValue(tr, dragKeyIdx_, 0);
      const float pv = yToVal(pos.y());
      const float slope = (v1 - pv) / std::max(1e-4f, static_cast<float>(dt * inf));
      kf.inInfluence = inf;
      kf.inSpeed = slope;
      if (broken) {
        kf.tangentMode = iota::model::KeyframeTangentMode::Broken;
      } else {
        kf.outSpeed = slope;
        kf.tangentMode = iota::model::KeyframeTangentMode::Continuous;
      }
      dragMutated_ = true;
      Q_EMIT owner_->graphMutated(true, QStringLiteral("Adjust Tangent"));
      update();
    }
  }

  void mouseReleaseEvent(QMouseEvent*) override {
    if (dragMutated_) {
      Q_EMIT owner_->graphMutated(false,
                                  dragKind_ == DragKind::Node ? QStringLiteral("Edit Keyframe Graph")
                                                              : QStringLiteral("Edit Keyframe Tangent"));
    }
    dragKind_ = DragKind::None;
    dragTrackIdx_ = -1;
    dragKeyIdx_ = -1;
    dragMutated_ = false;
  }

  void wheelEvent(QWheelEvent* ev) override {
    const double factor = (ev->angleDelta().y() > 0) ? 0.85 : 1.18;
    if (ev->modifiers() & Qt::ShiftModifier) {
      const float mid = 0.5f * (owner_->yMin_ + owner_->yMax_);
      const float half = std::max(0.01f, 0.5f * (owner_->yMax_ - owner_->yMin_) * static_cast<float>(factor));
      owner_->autoFitY_ = false;
      if (owner_->autoFitCheck_) owner_->autoFitCheck_->setChecked(false);
      owner_->yMin_ = mid - half;
      owner_->yMax_ = mid + half;
    } else {
      const double anchorSec = xToSec(ev->position().x());
      const double frac = (anchorSec - owner_->viewStartSec_) / std::max(0.05, owner_->viewDurationSec_);
      owner_->viewDurationSec_ = std::clamp(owner_->viewDurationSec_ * factor, 0.25, 600.0);
      owner_->viewStartSec_ = std::max(0.0, anchorSec - frac * owner_->viewDurationSec_);
    }
    update();
  }

 private:
  enum class DragKind { None, Scrub, Pan, Node, HandleIn, HandleOut };

  [[nodiscard]] QRect plotRect() const {
    return QRect(58, 20, std::max(40, width() - 68), std::max(40, height() - 34));
  }
  [[nodiscard]] double secToX(double s) const {
    const QRect r = plotRect();
    return r.left() + ((s - owner_->viewStartSec_) / std::max(0.05, owner_->viewDurationSec_)) * r.width();
  }
  [[nodiscard]] double xToSec(double px) const {
    const QRect r = plotRect();
    return owner_->viewStartSec_ + ((px - r.left()) / std::max(1, r.width())) * owner_->viewDurationSec_;
  }
  [[nodiscard]] double valToY(float v) const {
    const QRect r = plotRect();
    const float span = std::max(1e-4f, owner_->yMax_ - owner_->yMin_);
    return r.bottom() - ((v - owner_->yMin_) / span) * r.height();
  }
  [[nodiscard]] float yToVal(double py) const {
    const QRect r = plotRect();
    const float span = std::max(1e-4f, owner_->yMax_ - owner_->yMin_);
    return owner_->yMin_ + static_cast<float>((r.bottom() - py) / std::max(1, r.height())) * span;
  }

  void scrubPlayhead(double px) {
    const double local = std::max(0.0, xToSec(px));
    Q_EMIT owner_->seekRequested(owner_->activeCompStartSec() + local);
  }

  void computeYBounds(const std::vector<int>& visible) const {
    if (!owner_->project_) {
      owner_->yMin_ = 0.0f;
      owner_->yMax_ = 1.0f;
      return;
    }
    float minV = 1e30f;
    float maxV = -1e30f;
    auto expand = [&](float v) {
      if (std::isfinite(v)) {
        minV = std::min(minV, v);
        maxV = std::max(maxV, v);
      }
    };
    const auto& tracks = owner_->project_->desktopTracks;
    for (int ti : visible) {
      if (ti < 0 || ti >= static_cast<int>(tracks.size())) continue;
      const auto& tr = tracks[static_cast<size_t>(ti)];
      const int n = static_cast<int>(tr.keyframes.size());
      if (n <= 0 || !isTrackGraphInterpolated(tr)) continue;
      if (owner_->mode_ == GraphEditorWidget::GraphMode::Value) {
        const int maxComp = (tr.valueType == iota::model::KeyframeValueType::Vec2) ? 2 : 1;
        for (int comp = 0; comp < maxComp; ++comp) {
          for (int ki = 0; ki < n; ++ki) expand(keyframeScalarValue(tr, ki, comp));
          for (int s = 0; s + 1 < n; ++s) {
            iota::model::KeyframeSegmentBezier seg;
            if (!iota::model::getSegmentCubicBezier(tr, s, seg, comp) || seg.isHold) continue;
            for (int k = 1; k < 20; ++k) {
              const float u = static_cast<float>(k) / 20.0f;
              expand(evalCubicBezier1D(u, seg.v0, seg.p1v, seg.p2v, seg.v1));
            }
          }
        }
      } else {
        expand(0.0f);
        for (int s = 0; s + 1 < n; ++s) {
          const double t0 = tr.keyframes[static_cast<size_t>(s)].timeSec;
          const double t1 = tr.keyframes[static_cast<size_t>(s + 1)].timeSec;
          const double dt = t1 - t0;
          if (dt <= 1e-9) continue;
          for (int k = 0; k <= 20; ++k) {
            expand(iota::model::evaluateKeyframeTrackSpeed(tr, t0 + dt * (static_cast<double>(k) / 20.0)));
          }
        }
      }
    }
    if (minV > maxV) {
      owner_->yMin_ = 0.0f;
      owner_->yMax_ = 1.0f;
      return;
    }
    float span = maxV - minV;
    if (span < 0.02f) {
      const float mid = 0.5f * (minV + maxV);
      minV = mid - 0.5f;
      maxV = mid + 0.5f;
      span = 1.0f;
    }
    const float pad = span * 0.16f;
    owner_->yMin_ = minV - pad;
    owner_->yMax_ = maxV + pad;
  }

  GraphEditorWidget* owner_ = nullptr;
  DragKind dragKind_ = DragKind::None;
  int dragTrackIdx_ = -1;
  int dragKeyIdx_ = -1;
  bool dragMutated_ = false;
  double panStartX_ = 0.0;
  double panStartViewSec_ = 0.0;
};

GraphEditorWidget::GraphEditorWidget(iota::model::Project* project,
                                     iota::editor_core::ElementSelection* elemSelection,
                                     iota::editor_core::KeyframeSelection* keySelection,
                                     QWidget* parent)
    : QWidget(parent), project_(project), elemSel_(elemSelection), keySel_(keySelection) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(0, 0, 0, 0);
  root->setSpacing(0);

  auto* bar = new QHBoxLayout();
  bar->setContentsMargins(6, 4, 6, 4);
  bar->setSpacing(6);

  modeCombo_ = new QComboBox(this);
  modeCombo_->addItem(QStringLiteral("Value Graph"));
  modeCombo_->addItem(QStringLiteral("Speed Graph"));
  connect(modeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
    setMode(idx == 1 ? GraphMode::Speed : GraphMode::Value);
  });
  bar->addWidget(modeCombo_);

  autoFitCheck_ = new QCheckBox(QStringLiteral("Auto-Fit Y"), this);
  autoFitCheck_->setChecked(true);
  connect(autoFitCheck_, &QCheckBox::toggled, this, [this](bool on) {
    autoFitY_ = on;
    if (canvas_) canvas_->update();
  });
  bar->addWidget(autoFitCheck_);

  showAllCheck_ = new QCheckBox(QStringLiteral("All Comp Tracks"), this);
  showAllCheck_->setChecked(false);
  connect(showAllCheck_, &QCheckBox::toggled, this, [this](bool on) {
    showAllCompTracks_ = on;
    if (canvas_) canvas_->update();
  });
  bar->addWidget(showAllCheck_);

  auto* fitBtn = new QToolButton(this);
  fitBtn->setText(QStringLiteral("Fit"));
  connect(fitBtn, &QToolButton::clicked, this, [this]() { fitView(); });
  bar->addWidget(fitBtn);

  bar->addSpacing(8);
  auto addEaseBtn = [&](const QString& label, iota::model::KeyframeEasing ease) {
    auto* b = new QToolButton(this);
    b->setText(label);
    connect(b, &QToolButton::clicked, this, [this, ease]() { applyEasingToSelection(ease); });
    bar->addWidget(b);
  };
  addEaseBtn(QStringLiteral("Linear"), iota::model::KeyframeEasing::Linear);
  addEaseBtn(QStringLiteral("Hold"), iota::model::KeyframeEasing::Hold);
  addEaseBtn(QStringLiteral("Ease In"), iota::model::KeyframeEasing::EaseIn);
  addEaseBtn(QStringLiteral("Ease Out"), iota::model::KeyframeEasing::EaseOut);
  addEaseBtn(QStringLiteral("Easy Ease"), iota::model::KeyframeEasing::EaseInOut);

  bar->addStretch();
  auto* hint = new QLabel(QStringLiteral("Alt-drag handle to break · Shift+Wheel zoom Y"), this);
  hint->setStyleSheet(QStringLiteral("font-size: 11px; opacity: 0.7;"));
  bar->addWidget(hint);
  root->addLayout(bar);

  canvas_ = new GraphEditorCanvas(this);
  root->addWidget(canvas_, 1);
}

void GraphEditorWidget::setProject(iota::model::Project* project) {
  project_ = project;
  fitView();
}

void GraphEditorWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  if (canvas_) canvas_->update();
}

void GraphEditorWidget::setPlaybackState(double globalTimeSec, int targetFps) {
  globalTimeSec_ = globalTimeSec;
  targetFps_ = targetFps;
  if (canvas_) canvas_->update();
}

void GraphEditorWidget::setMode(GraphMode mode) {
  mode_ = mode;
  if (modeCombo_ && modeCombo_->currentIndex() != static_cast<int>(mode)) {
    modeCombo_->setCurrentIndex(static_cast<int>(mode));
  }
  if (canvas_) canvas_->update();
}

void GraphEditorWidget::fitView() {
  const auto vis = visibleTrackIndices();
  if (project_ && !vis.empty()) {
    double minT = 1e30;
    double maxT = -1e30;
    for (int ti : vis) {
      if (ti < 0 || ti >= static_cast<int>(project_->desktopTracks.size())) continue;
      for (const auto& kf : project_->desktopTracks[static_cast<size_t>(ti)].keyframes) {
        minT = std::min(minT, kf.timeSec);
        maxT = std::max(maxT, kf.timeSec);
      }
    }
    if (minT <= maxT) {
      const double span = std::max(0.5, maxT - minT);
      viewStartSec_ = std::max(0.0, minT - span * 0.1);
      viewDurationSec_ = span * 1.2;
    } else {
      viewStartSec_ = 0.0;
      viewDurationSec_ = std::max(1.0, activeCompDurationSec());
    }
  } else {
    viewStartSec_ = 0.0;
    viewDurationSec_ = std::max(1.0, activeCompDurationSec());
  }
  autoFitY_ = true;
  if (autoFitCheck_) autoFitCheck_->setChecked(true);
  if (canvas_) canvas_->update();
}

void GraphEditorWidget::refreshFromProject() {
  if (canvas_) canvas_->update();
}

void GraphEditorWidget::applyEasingToSelection(iota::model::KeyframeEasing easing) {
  if (!project_ || !keySel_) return;
  auto res = iota::editor_core::edits::applyEasyEase(*project_, *keySel_, easing);
  if (res.mutated) {
    Q_EMIT graphMutated(false, QString::fromStdString(res.undoLabel));
    Q_EMIT statusMessage(QString::fromStdString(res.statusMessage));
    if (canvas_) canvas_->update();
  }
}

void GraphEditorWidget::renderCanvasTo(QPaintDevice& target) {
  if (!canvas_) return;
  QPainter p(&target);
  p.setRenderHint(QPainter::Antialiasing, true);
  canvas_->paintTo(p, QRect(0, 0, target.width(), target.height()));
}

std::vector<int> GraphEditorWidget::visibleTrackIndices() const {
  std::vector<int> out;
  if (!project_) return out;
  const int compIdx = elemSel_ ? elemSel_->primaryCompIdx : 0;
  const auto& tracks = project_->desktopTracks;

  if (!showAllCompTracks_ && keySel_ && !keySel_->selectedKeys.empty()) {
    for (const auto& s : keySel_->selectedKeys) {
      if (s.trackIdx >= 0 && s.trackIdx < static_cast<int>(tracks.size()) &&
          tracks[static_cast<size_t>(s.trackIdx)].compositionIndex == compIdx &&
          std::find(out.begin(), out.end(), s.trackIdx) == out.end()) {
        out.push_back(s.trackIdx);
      }
    }
    if (!out.empty()) return out;
  }

  if (!showAllCompTracks_ && elemSel_ && elemSel_->primaryElemIdx >= 0) {
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
      const auto& tr = tracks[static_cast<size_t>(i)];
      if (tr.compositionIndex == compIdx && tr.elementIndex == elemSel_->primaryElemIdx) {
        out.push_back(i);
      }
    }
    if (!out.empty()) return out;
  }

  for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
    if (tracks[static_cast<size_t>(i)].compositionIndex == compIdx) {
      out.push_back(i);
    }
  }
  return out;
}

double GraphEditorWidget::activeCompStartSec() const noexcept {
  if (!project_ || !elemSel_) return 0.0;
  const int ci = elemSel_->primaryCompIdx;
  if (ci < 0 || ci >= static_cast<int>(project_->compositions.size())) return 0.0;
  return std::max(0.0, static_cast<double>(
                           project_->compositions[static_cast<size_t>(ci)].props.getFloat("startOffsetSec", 0.0f)));
}

double GraphEditorWidget::activeCompDurationSec() const noexcept {
  double dur = 10.0;
  if (project_) {
    if (project_->metadata.workAreaEndSec > 0.0) {
      dur = std::max(dur, project_->metadata.workAreaEndSec);
    }
    for (const auto& tr : project_->desktopTracks) {
      for (const auto& kf : tr.keyframes) {
        dur = std::max(dur, kf.timeSec + 1.0);
      }
    }
  }
  return dur;
}

}  // namespace iota::studio_qt
