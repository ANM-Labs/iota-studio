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

#include "sound_keys_widget.hpp"

#include "scrub_spin_box.hpp"

#include "iota/dsp/sound_keys.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace iota::studio_qt {

namespace {

std::string rangeKey(int idx, const char* suffix) {
  return "range" + std::to_string(idx + 1) + suffix;
}

std::string rangeGroup(int idx) {
  return std::to_string(idx + 1) + "_range" + std::to_string(idx + 1);
}

QColor rangeColorFor(const EditorSurfaceTokens& t, int r) {
  switch (r) {
    case 0: return t.soundKeysR1;
    case 1: return t.soundKeysR2;
    default: return t.soundKeysR3;
  }
}

QString formatHzShort(float hz) {
  char buf[32]{};
  if (hz >= 1000.0f) {
    std::snprintf(buf, sizeof(buf), "%.1fk", hz / 1000.0f);
  } else {
    std::snprintf(buf, sizeof(buf), "%.0f", hz);
  }
  return QString::fromLatin1(buf);
}

QString formatRangeFreqLabel(float f0, float f1, const std::vector<float>& freqsHz) {
  if (freqsHz.size() >= 2) {
    const int n = static_cast<int>(freqsHz.size());
    const int i0 = std::clamp(static_cast<int>(std::floor(f0 * static_cast<float>(n - 1) + 0.5f)), 0, n - 1);
    const int i1 = std::clamp(static_cast<int>(std::floor(f1 * static_cast<float>(n - 1) + 0.5f)), i0, n - 1);
    return formatHzShort(freqsHz[static_cast<size_t>(i0)]) + QStringLiteral("-") +
           formatHzShort(freqsHz[static_cast<size_t>(i1)]) + QStringLiteral("Hz");
  }
  return QStringLiteral("%1-%2%").arg(qRound(f0 * 100.0f)).arg(qRound(f1 * 100.0f));
}

float computeCanvasCeiling(const iota::model::Element& el,
                           const iota::dsp::SoundKeysConfig& cfg,
                           const iota::engine::RenderFrameStats& stats) {
  const bool autoScale = el.props.getBool("autoScaleCeiling", true);
  float ceilVal = std::clamp(el.props.getFloat("displayCeiling", 50.0f), 5.0f, 10000.0f);
  if (autoScale) {
    ceilVal = std::max(ceilVal, stats.soundKeysCeiling);
    for (const auto& rc : cfg.ranges) {
      if (rc.enabled) {
        ceilVal = std::max(ceilVal, rc.maxAmplitude * 1.05f);
      }
    }
  }
  return std::max(5.0f, ceilVal);
}

}  // namespace

class SoundKeysMeterBar : public QWidget {
 public:
  explicit SoundKeysMeterBar(QWidget* parent = nullptr) : QWidget(parent) {
    setFixedHeight(14);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  }

  void setState(const EditorSurfaceTokens& tokens, const QColor& fillCol, float fraction) {
    tokens_ = tokens;
    fillCol_ = fillCol;
    frac_ = std::clamp(fraction, 0.0f, 1.0f);
    update();
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(tokens_.borderSubtle, 1.0));
    p.setBrush(tokens_.panelElevatedBg);
    p.drawRoundedRect(r, 2.0, 2.0);
    if (frac_ > 0.002f) {
      const QRectF bar(r.left() + 1.0, r.top() + 1.0, (r.width() - 2.0) * frac_, r.height() - 2.0);
      p.setPen(Qt::NoPen);
      p.setBrush(fillCol_);
      p.drawRoundedRect(bar, 1.5, 1.5);
    }
  }

 private:
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  QColor fillCol_{64, 156, 255};
  float frac_ = 0.0f;
};

class SoundKeysCanvas : public QWidget {
 public:
  std::function<iota::model::Element*()> elementGetter;
  std::function<void(bool liveOnly, const QString& label)> onChanged;

  explicit SoundKeysCanvas(QWidget* parent = nullptr) : QWidget(parent) {
    setMinimumHeight(110);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  }

  void setState(const EditorSurfaceTokens& tokens,
                int activeRange,
                const iota::engine::RenderFrameStats* stats) {
    tokens_ = tokens;
    activeRange_ = std::clamp(activeRange, 0, 2);
    stats_ = stats;
    update();
  }

 protected:
  void paintEvent(QPaintEvent* /*event*/) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.fillRect(r, tokens_.panelBg);

    // Grid lines
    p.setPen(QPen(tokens_.borderSubtle, 1.0));
    for (int q = 1; q <= 3; ++q) {
      const double y = r.top() + (static_cast<double>(q) * 0.25) * r.height();
      p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }

    auto* el = elementGetter ? elementGetter() : nullptr;
    if (!el || !stats_) {
      p.setPen(QPen(tokens_.borderStrong, 1.0));
      p.drawRoundedRect(r, tokens_.radiusSm, tokens_.radiusSm);
      return;
    }

    const auto cfg = iota::dsp::soundKeysConfigFromElement(*el);
    const float ceilVal = dragging_ ? dragCeiling_ : computeCanvasCeiling(*el, cfg, *stats_);

    // Spectrum bars
    const auto& bars = stats_->soundKeysSpectrum;
    const int nBars = static_cast<int>(bars.size());
    if (nBars > 0) {
      const double barSpan = r.width() / static_cast<double>(nBars);
      const auto& actRange = cfg.ranges[static_cast<size_t>(activeRange_)];
      for (int i = 0; i < nBars; ++i) {
        const double x0 = r.left() + static_cast<double>(i) * barSpan;
        const double bw = std::max(1.0, barSpan - 1.0);
        const float normU = (nBars > 1) ? (static_cast<float>(i) / static_cast<float>(nBars - 1)) : 0.0f;
        const float magFrac = std::clamp(bars[static_cast<size_t>(i)] / ceilVal, 0.0f, 1.0f);
        const double bh = magFrac * r.height();
        if (bh > 0.5) {
          const bool inActive = actRange.enabled && normU >= actRange.minFreq && normU <= actRange.maxFreq;
          QColor col = inActive ? tokens_.waveformStroke : tokens_.waveformFill;
          p.fillRect(QRectF(x0, r.bottom() - bh, bw, bh), col);
        }
      }
    }

    // R1 / R2 / R3 range boxes
    QFont tagFont = p.font();
    tagFont.setBold(true);
    tagFont.setPointSizeF(std::max(7.5, tagFont.pointSizeF() - 1.0));
    p.setFont(tagFont);

    for (int ri = 0; ri < 3; ++ri) {
      const auto& rc = cfg.ranges[static_cast<size_t>(ri)];
      const bool isActive = (ri == activeRange_);
      QColor solid = rangeColorFor(tokens_, ri);
      QColor fill = solid;
      fill.setAlpha(isActive ? 68 : 28);

      const double xL = r.left() + rc.minFreq * r.width();
      const double xR = std::max(xL + 3.0, r.left() + rc.maxFreq * r.width());
      const double a0 = std::clamp(rc.minAmplitude / ceilVal, 0.0f, 1.0f);
      const double a1 = std::clamp(rc.maxAmplitude / ceilVal, 0.0f, 1.0f);
      const double yB = r.bottom() - a0 * r.height();
      const double yT = std::min(yB - 3.0, r.bottom() - a1 * r.height());
      const QRectF box(xL, yT, xR - xL, yB - yT);

      if (rc.enabled) {
        p.fillRect(box, fill);
      }
      QColor borderCol = rc.enabled ? solid : tokens_.textMuted;
      p.setPen(QPen(borderCol, isActive ? 2.0 : 1.0));
      p.setBrush(Qt::NoBrush);
      p.drawRoundedRect(box, 2.0, 2.0);
      if (box.width() >= 20.0 && box.height() >= 14.0) {
        p.drawText(box.adjusted(3.0, 1.0, 0.0, 0.0), Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("R%1").arg(ri + 1));
      }
    }

    // Peak / ceiling badge
    const QString badge = QStringLiteral("Peak %1 / Ceil %2")
                              .arg(qRound(stats_->soundKeysPeak))
                              .arg(qRound(ceilVal));
    p.setPen(tokens_.textSecondary);
    p.drawText(r.adjusted(4.0, 3.0, -6.0, 0.0), Qt::AlignRight | Qt::AlignTop, badge);

    p.setPen(QPen(tokens_.borderStrong, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, tokens_.radiusSm, tokens_.radiusSm);
  }

  void mousePressEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton && elementGetter && stats_) {
      if (auto* el = elementGetter()) {
        const auto cfg = iota::dsp::soundKeysConfigFromElement(*el);
        dragCeiling_ = computeCanvasCeiling(*el, cfg, *stats_);
        dragRange_ = activeRange_;
        startU_ = std::clamp(static_cast<float>(event->position().x() / std::max(1, width())), 0.0f, 1.0f);
        startAmpFrac_ = std::clamp(
            static_cast<float>((height() - event->position().y()) / std::max(1, height())), 0.0f, 1.0f);
        dragging_ = true;
        applyDrag(startU_, startAmpFrac_, true);
        event->accept();
        return;
      }
    }
    QWidget::mousePressEvent(event);
  }

  void mouseMoveEvent(QMouseEvent* event) override {
    const float u = std::clamp(static_cast<float>(event->position().x() / std::max(1, width())), 0.0f, 1.0f);
    const float ampFrac = std::clamp(
        static_cast<float>((height() - event->position().y()) / std::max(1, height())), 0.0f, 1.0f);
    if (dragging_) {
      applyDrag(u, ampFrac, true);
      event->accept();
      return;
    }
    if (elementGetter && stats_) {
      if (auto* el = elementGetter()) {
        const auto cfg = iota::dsp::soundKeysConfigFromElement(*el);
        const float ceilVal = computeCanvasCeiling(*el, cfg, *stats_);
        const QString ftxt = formatRangeFreqLabel(u, u, stats_->soundKeysBarFreqsHz);
        setToolTip(QStringLiteral("Cursor: %1 | Amp: %2\nDrag to set R%3 range")
                       .arg(ftxt)
                       .arg(ampFrac * ceilVal, 0, 'f', 1)
                       .arg(activeRange_ + 1));
      }
    }
    QWidget::mouseMoveEvent(event);
  }

  void mouseReleaseEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton && dragging_) {
      dragging_ = false;
      if (onChanged) {
        onChanged(false, QStringLiteral("Adjust Sound Keys Range %1").arg(dragRange_ + 1));
      }
      update();
      event->accept();
      return;
    }
    QWidget::mouseReleaseEvent(event);
  }

 private:
  void applyDrag(float curU, float curAmpFrac, bool live) {
    auto* el = elementGetter ? elementGetter() : nullptr;
    if (!el) return;
    float f0 = std::min(startU_, curU);
    float f1 = std::max(startU_, curU);
    if (f1 - f0 < 0.015f) {
      f1 = std::min(1.0f, f0 + 0.04f);
      f0 = std::max(0.0f, f1 - 0.04f);
    }
    float a0 = std::min(startAmpFrac_, curAmpFrac) * dragCeiling_;
    float a1 = std::max(startAmpFrac_, curAmpFrac) * dragCeiling_;
    if (a1 - a0 < 2.0f) {
      a1 = std::min(dragCeiling_, a0 + dragCeiling_ * 0.25f);
    }
    const std::string grp = rangeGroup(dragRange_);
    el->props.setBool(rangeKey(dragRange_, "Enabled"), true, grp, "b");
    el->props.setFloat(rangeKey(dragRange_, "MinFreq"), f0, 0.0f, 1.0f, grp);
    el->props.setFloat(rangeKey(dragRange_, "MaxFreq"), f1, 0.0f, 1.0f, grp);
    el->props.setFloat(rangeKey(dragRange_, "MinAmp"), a0, 0.0f, std::max(1000.0f, dragCeiling_), grp);
    el->props.setFloat(rangeKey(dragRange_, "MaxAmp"), a1, 1.0f, std::max(2000.0f, dragCeiling_), grp);
    update();
    if (onChanged) {
      onChanged(live, QStringLiteral("Adjust Sound Keys Range %1").arg(dragRange_ + 1));
    }
  }

  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  const iota::engine::RenderFrameStats* stats_ = nullptr;
  int activeRange_ = 0;
  bool dragging_ = false;
  int dragRange_ = 0;
  float startU_ = 0.0f;
  float startAmpFrac_ = 0.0f;
  float dragCeiling_ = 50.0f;
};

SoundKeysWidget::SoundKeysWidget(iota::model::Project* project,
                                 iota::editor_core::ElementSelection* selection,
                                 QWidget* parent)
    : QWidget(parent), project_(project), selection_(selection) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(6);

  // Empty state
  emptyStateWidget_ = new QWidget(this);
  auto* emptyLay = new QVBoxLayout(emptyStateWidget_);
  emptyLay->addStretch(1);
  auto* emptyLbl = new QLabel(QStringLiteral("No SoundKeys layer found in project."), emptyStateWidget_);
  emptyLbl->setAlignment(Qt::AlignCenter);
  emptyLbl->setWordWrap(true);
  emptyLay->addWidget(emptyLbl);
  auto* addBtn = new QPushButton(QStringLiteral("+ Add SoundKeys Layer"), emptyStateWidget_);
  connect(addBtn, &QPushButton::clicked, this, [this]() { Q_EMIT requestAddSoundKeysLayer(); });
  emptyLay->addWidget(addBtn, 0, Qt::AlignCenter);
  emptyLay->addStretch(1);
  root->addWidget(emptyStateWidget_);

  // Active state
  activeHost_ = new QWidget(this);
  auto* v = new QVBoxLayout(activeHost_);
  v->setContentsMargins(0, 0, 0, 0);
  v->setSpacing(6);

  targetNameLabel_ = new QLabel(activeHost_);
  QFont nf = targetNameLabel_->font();
  nf.setBold(true);
  targetNameLabel_->setFont(nf);
  v->addWidget(targetNameLabel_);

  auto* btnRow = new QHBoxLayout();
  btnRow->setSpacing(3);
  btnRow->addWidget(new QLabel(QStringLiteral("Range:"), activeHost_));
  for (int r = 0; r < 3; ++r) {
    auto* btn = new QPushButton(QStringLiteral("R%1").arg(r + 1), activeHost_);
    btn->setCheckable(true);
    btn->setFixedWidth(40);
    connect(btn, &QPushButton::clicked, this, [this, r]() { setActiveRangeIndex(r); });
    rangeBtns_[static_cast<size_t>(r)] = btn;
    btnRow->addWidget(btn);
  }
  fullBtn_ = new QPushButton(QStringLiteral("Full"), activeHost_);
  fullBtn_->setToolTip(QStringLiteral("Expand active range to cover full frequency & amplitude spectrum"));
  connect(fullBtn_, &QPushButton::clicked, this, [this]() {
    auto* el = findTargetSoundKeysElement();
    if (!el) return;
    const auto cfg = iota::dsp::soundKeysConfigFromElement(*el);
    const float ceilVal = computeCanvasCeiling(*el, cfg, lastStats_);
    const std::string grp = rangeGroup(activeRangeIdx_);
    el->props.setBool(rangeKey(activeRangeIdx_, "Enabled"), true, grp, "b");
    el->props.setFloat(rangeKey(activeRangeIdx_, "MinFreq"), 0.0f, 0.0f, 1.0f, grp);
    el->props.setFloat(rangeKey(activeRangeIdx_, "MaxFreq"), 1.0f, 0.0f, 1.0f, grp);
    el->props.setFloat(rangeKey(activeRangeIdx_, "MinAmp"), 0.0f, 0.0f, std::max(1000.0f, ceilVal), grp);
    el->props.setFloat(rangeKey(activeRangeIdx_, "MaxAmp"), ceilVal, 1.0f, std::max(2000.0f, ceilVal), grp);
    syncControlsFromElement();
    Q_EMIT soundKeysModified(false, QStringLiteral("Set Full Spectrum Range"));
  });
  btnRow->addWidget(fullBtn_);
  btnRow->addStretch(1);
  v->addLayout(btnRow);

  canvas_ = new SoundKeysCanvas(activeHost_);
  canvas_->elementGetter = [this]() { return findTargetSoundKeysElement(); };
  canvas_->onChanged = [this](bool live, const QString& label) {
    if (!live) {
      syncControlsFromElement();
    }
    Q_EMIT soundKeysModified(live, label);
  };
  v->addWidget(canvas_, 1);

  // Per-range live meters
  for (int r = 0; r < 3; ++r) {
    auto* mr = new QHBoxLayout();
    mr->setSpacing(4);
    auto* cb = new QCheckBox(activeHost_);
    connect(cb, &QCheckBox::toggled, this, [this, r](bool checked) {
      if (updatingUi_) return;
      auto* el = findTargetSoundKeysElement();
      if (!el) return;
      el->props.setBool(rangeKey(r, "Enabled"), checked, rangeGroup(r), "b");
      canvas_->update();
      Q_EMIT soundKeysModified(false, QStringLiteral("Toggle Sound Keys Range %1").arg(r + 1));
    });
    meterChecks_[static_cast<size_t>(r)] = cb;
    mr->addWidget(cb);

    auto* rbtn = new QPushButton(QStringLiteral("R%1").arg(r + 1), activeHost_);
    rbtn->setFixedWidth(34);
    connect(rbtn, &QPushButton::clicked, this, [this, r]() { setActiveRangeIndex(r); });
    meterBtns_[static_cast<size_t>(r)] = rbtn;
    mr->addWidget(rbtn);

    auto* bar = new SoundKeysMeterBar(activeHost_);
    meterBars_[static_cast<size_t>(r)] = bar;
    mr->addWidget(bar, 1);

    auto* lbl = new QLabel(QStringLiteral("0.00"), activeHost_);
    lbl->setMinimumWidth(84);
    QFont mf = lbl->font();
    mf.setStyleHint(QFont::Monospace);
    mf.setPointSizeF(std::max(7.5, mf.pointSizeF() - 1.0));
    lbl->setFont(mf);
    meterLabels_[static_cast<size_t>(r)] = lbl;
    mr->addWidget(lbl);
    v->addLayout(mr);
  }

  // Active range controls
  auto* form = new QFormLayout();
  form->setSpacing(4);
  modeCombo_ = new QComboBox(activeHost_);
  modeCombo_->addItems({QStringLiteral("Peak"), QStringLiteral("Average"), QStringLiteral("OnOff")});
  connect(modeCombo_, &QComboBox::currentTextChanged, this, [this](const QString& txt) {
    if (updatingUi_) return;
    if (auto* el = findTargetSoundKeysElement()) {
      el->props.setString(rangeKey(activeRangeIdx_, "Mode"), txt.toStdString(),
                          "sel Average Peak OnOff", rangeGroup(activeRangeIdx_));
      Q_EMIT soundKeysModified(false, QStringLiteral("Change Sound Keys Mode"));
    }
  });
  form->addRow(QStringLiteral("Mode"), modeCombo_);

  falloffCombo_ = new QComboBox(activeHost_);
  falloffCombo_->addItems(
      {QStringLiteral("Exponential"), QStringLiteral("Linear"), QStringLiteral("None"), QStringLiteral("Integrate")});
  connect(falloffCombo_, &QComboBox::currentTextChanged, this, [this](const QString& txt) {
    if (updatingUi_) return;
    if (auto* el = findTargetSoundKeysElement()) {
      el->props.setString(rangeKey(activeRangeIdx_, "Falloff"), txt.toStdString(),
                          "sel None Linear Exponential Integrate", rangeGroup(activeRangeIdx_));
      Q_EMIT soundKeysModified(false, QStringLiteral("Change Sound Keys Falloff"));
    }
  });
  form->addRow(QStringLiteral("Falloff"), falloffCombo_);

  falloffSecSpin_ = new ScrubSpinBox(activeHost_);
  falloffSecSpin_->setSurfaceTokens(tokens_);
  falloffSecSpin_->setRange(0.01, 5.0, true);
  falloffSecSpin_->setStep(0.01);
  falloffSecSpin_->setDecimals(2);
  falloffSecSpin_->setSuffix(QStringLiteral(" s"));
  connect(falloffSecSpin_, &ScrubSpinBox::valueChanged, this, [this](double val) {
    if (updatingUi_) return;
    if (auto* el = findTargetSoundKeysElement()) {
      el->props.setFloat(rangeKey(activeRangeIdx_, "FalloffSec"), static_cast<float>(val),
                         0.01f, 5.0f, rangeGroup(activeRangeIdx_));
      Q_EMIT soundKeysModified(true, QStringLiteral("Adjust Sound Keys Falloff"));
    }
  });
  connect(falloffSecSpin_, &ScrubSpinBox::editCommitted, this, [this](double val) {
    if (updatingUi_) return;
    if (auto* el = findTargetSoundKeysElement()) {
      el->props.setFloat(rangeKey(activeRangeIdx_, "FalloffSec"), static_cast<float>(val),
                         0.01f, 5.0f, rangeGroup(activeRangeIdx_));
      Q_EMIT soundKeysModified(false, QStringLiteral("Adjust Sound Keys Falloff"));
    }
  });
  form->addRow(QStringLiteral("Falloff Time"), falloffSecSpin_);
  v->addLayout(form);

  auto* hint = new QLabel(QStringLiteral("Bind via MVar/measureWhat -> SoundKeys1..3 / SoundKeysShake1..3"), activeHost_);
  hint->setWordWrap(true);
  hint->setEnabled(false);
  v->addWidget(hint);

  root->addWidget(activeHost_);
  refreshFromProject();
}

void SoundKeysWidget::setProject(iota::model::Project* project) {
  project_ = project;
  refreshFromProject();
}

void SoundKeysWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  if (falloffSecSpin_) falloffSecSpin_->setSurfaceTokens(tokens_);
  updateRangeButtonsStyle();
  if (canvas_) canvas_->setState(tokens_, activeRangeIdx_, &lastStats_);
  updateLiveStats(lastStats_);
}

void SoundKeysWidget::setActiveRangeIndex(int idx) {
  activeRangeIdx_ = std::clamp(idx, 0, 2);
  updateRangeButtonsStyle();
  syncControlsFromElement();
  if (canvas_) canvas_->setState(tokens_, activeRangeIdx_, &lastStats_);
}

iota::model::Element* SoundKeysWidget::findTargetSoundKeysElement() const {
  if (!project_) return nullptr;
  // Prefer currently selected SoundKeys element, then active comp, then any comp.
  if (selection_ && selection_->primaryCompIdx >= 0 &&
      selection_->primaryCompIdx < static_cast<int>(project_->compositions.size())) {
    auto& comp = project_->compositions[static_cast<size_t>(selection_->primaryCompIdx)];
    if (selection_->primaryElemIdx >= 0 &&
        selection_->primaryElemIdx < static_cast<int>(comp.elements.size())) {
      auto& selEl = comp.elements[static_cast<size_t>(selection_->primaryElemIdx)];
      if (selEl.type == iota::model::ElementType::SoundKeys) return &selEl;
    }
    for (auto& el : comp.elements) {
      if (el.type == iota::model::ElementType::SoundKeys) return &el;
    }
  }
  for (auto& comp : project_->compositions) {
    for (auto& el : comp.elements) {
      if (el.type == iota::model::ElementType::SoundKeys) return &el;
    }
  }
  return nullptr;
}

void SoundKeysWidget::updateRangeButtonsStyle() {
  for (int r = 0; r < 3; ++r) {
    const QColor c = rangeColorFor(tokens_, r);
    const bool isActive = (r == activeRangeIdx_);
    QColor bg = c;
    bg.setAlpha(isActive ? 225 : 65);
    const QColor fg = isActive ? QColor(14, 16, 22) : tokens_.textPrimary;
    const QString ss = QStringLiteral("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 3px; font-weight: bold; }")
                           .arg(bg.name(QColor::HexArgb), fg.name(QColor::HexRgb), c.name(QColor::HexRgb));
    if (rangeBtns_[static_cast<size_t>(r)]) {
      rangeBtns_[static_cast<size_t>(r)]->setChecked(isActive);
      rangeBtns_[static_cast<size_t>(r)]->setStyleSheet(ss);
    }
    if (meterBtns_[static_cast<size_t>(r)]) {
      meterBtns_[static_cast<size_t>(r)]->setStyleSheet(ss);
    }
  }
}

void SoundKeysWidget::syncControlsFromElement() {
  auto* el = findTargetSoundKeysElement();
  if (!el) return;
  updatingUi_ = true;
  const auto cfg = iota::dsp::soundKeysConfigFromElement(*el);
  targetNameLabel_->setText(QString::fromStdString(el->displayName));
  for (int r = 0; r < 3; ++r) {
    meterChecks_[static_cast<size_t>(r)]->setChecked(cfg.ranges[static_cast<size_t>(r)].enabled);
  }
  const auto& arc = cfg.ranges[static_cast<size_t>(activeRangeIdx_)];
  modeCombo_->setCurrentText(QString::fromUtf8(iota::dsp::soundKeysRangeModeToString(arc.rangeMode).data()));
  falloffCombo_->setCurrentText(QString::fromUtf8(iota::dsp::soundKeysFalloffModeToString(arc.falloffMode).data()));
  falloffSecSpin_->setValue(arc.falloffTimeSec, false);
  updatingUi_ = false;
}

void SoundKeysWidget::refreshFromProject() {
  const bool hasTarget = (findTargetSoundKeysElement() != nullptr);
  emptyStateWidget_->setVisible(!hasTarget);
  activeHost_->setVisible(hasTarget);
  updateRangeButtonsStyle();
  if (hasTarget) {
    syncControlsFromElement();
  }
  if (canvas_) {
    canvas_->setState(tokens_, activeRangeIdx_, &lastStats_);
  }
}

void SoundKeysWidget::updateLiveStats(const iota::engine::RenderFrameStats& stats) {
  lastStats_ = stats;
  auto* el = findTargetSoundKeysElement();
  if (!el) return;
  if (canvas_) {
    canvas_->setState(tokens_, activeRangeIdx_, &lastStats_);
  }
  const auto cfg = iota::dsp::soundKeysConfigFromElement(*el);
  for (int r = 0; r < 3; ++r) {
    const auto& rc = cfg.ranges[static_cast<size_t>(r)];
    const float outVal = stats.soundKeysOutputs[static_cast<size_t>(r)];
    const float span = rc.outputMax - rc.outputMin;
    const float frac = (std::abs(span) > 1e-5f) ? std::clamp((outVal - rc.outputMin) / span, 0.0f, 1.0f) : 0.0f;
    if (meterBars_[static_cast<size_t>(r)]) {
      meterBars_[static_cast<size_t>(r)]->setState(tokens_, rangeColorFor(tokens_, r), frac);
    }
    if (meterLabels_[static_cast<size_t>(r)]) {
      const QString hzLbl = formatRangeFreqLabel(rc.minFreq, rc.maxFreq, stats.soundKeysBarFreqsHz);
      meterLabels_[static_cast<size_t>(r)]->setText(
          QStringLiteral("%1 | %2").arg(hzLbl).arg(outVal, 0, 'f', 2));
    }
  }
}

}  // namespace iota::studio_qt
