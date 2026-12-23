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

#include "property_inspector_widget.hpp"

#include "scrub_spin_box.hpp"

#include "iota/core/utf8_path.hpp"
#include "iota/editor_core/property_schema.hpp"
#include "iota/model/keyframes.hpp"
#include "iota/model/measured_var.hpp"
#include "iota/model/property_docs.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>
#include <vector>

namespace iota::studio_qt {

namespace {

QWidget* makeCollapsibleSection(const QString& title,
                                const QString& tooltip,
                                bool initiallyOpen,
                                QWidget* bodyWidget,
                                QWidget* parent) {
  auto* container = new QWidget(parent);
  auto* vbox = new QVBoxLayout(container);
  vbox->setContentsMargins(0, 2, 0, 2);
  vbox->setSpacing(2);

  auto* toggle = new QToolButton(container);
  toggle->setText(title);
  toggle->setCheckable(true);
  toggle->setChecked(initiallyOpen);
  toggle->setArrowType(initiallyOpen ? Qt::DownArrow : Qt::RightArrow);
  toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  toggle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  if (!tooltip.isEmpty()) {
    toggle->setToolTip(tooltip);
  }
  QFont f = toggle->font();
  f.setBold(true);
  toggle->setFont(f);

  bodyWidget->setVisible(initiallyOpen);
  QObject::connect(toggle, &QToolButton::toggled, bodyWidget, [toggle, bodyWidget](bool checked) {
    toggle->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    bodyWidget->setVisible(checked);
  });

  vbox->addWidget(toggle);
  vbox->addWidget(bodyWidget);
  return container;
}

double readEntryDouble(const iota::model::PropertyEntry& entry, double fallback = 0.0) {
  if (const auto* d = std::get_if<double>(&entry.value)) return *d;
  if (const auto* i = std::get_if<int64_t>(&entry.value)) return static_cast<double>(*i);
  if (const auto* b = std::get_if<bool>(&entry.value)) return *b ? 1.0 : 0.0;
  return fallback;
}

bool readEntryBool(const iota::model::PropertyEntry& entry, bool fallback = false) {
  if (const auto* b = std::get_if<bool>(&entry.value)) return *b;
  if (const auto* i = std::get_if<int64_t>(&entry.value)) return *i != 0;
  if (const auto* d = std::get_if<double>(&entry.value)) return *d != 0.0;
  return fallback;
}

std::string readEntryString(const iota::model::PropertyEntry& entry, std::string_view fallback = "") {
  if (const auto* s = std::get_if<std::string>(&entry.value)) return *s;
  return std::string(fallback);
}

iota::model::MVariableFloat readEntryMVar(const iota::model::PropertyEntry& entry) {
  if (const auto* mw = entry.findChild("measureWhat")) {
    const std::string what = readEntryString(*mw, "Nothing");
    const float a = entry.findChild("A") ? static_cast<float>(readEntryDouble(*entry.findChild("A"), 0.5)) : 0.5f;
    const float b = entry.findChild("B") ? static_cast<float>(readEntryDouble(*entry.findChild("B"), 0.5)) : 0.5f;
    return iota::model::MVariableFloat{{iota::model::MeasuredVar{what.empty() ? "Nothing" : what, a, b}}};
  }
  const std::string raw = readEntryString(entry);
  if (raw.empty()) {
    iota::model::MVariableFloat def;
    def.slots.push_back(iota::model::MeasuredVar{"Nothing", 0.5f, 0.5f});
    return def;
  }
  return iota::model::parseMVarString(raw);
}

void writeEntryMVar(iota::model::PropertyEntry& entry, const iota::model::MVariableFloat& mvar) {
  if (!entry.children.empty() && entry.findChild("measureWhat")) {
    const auto slot = mvar.slots.empty() ? iota::model::MeasuredVar{} : mvar.slots[0];
    entry.getOrAddChild("measureWhat").value = slot.measureWhat;
    if (slot.measureWhat != "Nothing") {
      entry.getOrAddChild("A").value = static_cast<double>(slot.a);
      entry.getOrAddChild("B").value = static_cast<double>(slot.b);
    }
    entry.value = std::string("");
  } else {
    entry.value = iota::model::formatMVarString(mvar);
  }
}

QString qColorStyleSheet(const QColor& c) {
  return QStringLiteral("background-color: %1; border: 1px solid #666; border-radius: 3px; min-height: 20px;")
      .arg(c.name(QColor::HexArgb));
}

QString formatPropertyTooltip(iota::model::ElementType ownerType,
                              std::string_view key,
                              const iota::model::PropertyEntry& entry) {
  QString tip = QStringLiteral("Key: %1\nType: %2")
                    .arg(QString::fromUtf8(key.data(), static_cast<qsizetype>(key.size())))
                    .arg(QString::fromStdString(entry.typeTag));
  if (const auto* doc = iota::model::findPropertyDoc(ownerType, key)) {
    if (!doc->summary.empty()) {
      tip.prepend(QString::fromUtf8(doc->summary.data(), static_cast<qsizetype>(doc->summary.size())) +
                  QStringLiteral("\n\n"));
    }
  }
  return tip;
}

bool isKeyframeableTag(iota::model::PropertyTypeTag tag) noexcept {
  using iota::model::PropertyTypeTag;
  switch (tag) {
    case PropertyTypeTag::Bool:
    case PropertyTypeTag::ProBool:
    case PropertyTypeTag::Int:
    case PropertyTypeTag::Float:
    case PropertyTypeTag::Vec2f:
    case PropertyTypeTag::Vec3f:
    case PropertyTypeTag::Quat:
    case PropertyTypeTag::ColorRgb:
    case PropertyTypeTag::ColorRgba:
    case PropertyTypeTag::ColorRgbHl:
    case PropertyTypeTag::ColorHsla4f:
    case PropertyTypeTag::ColorHslaAlpha4f:
    case PropertyTypeTag::Text:
    case PropertyTypeTag::ProText:
      return true;
    default:
      return false;
  }
}

std::vector<uint8_t> readFileBytes(const std::filesystem::path& path) {
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) return {};
  const auto sz = ifs.tellg();
  if (sz <= 0) return {};
  std::vector<uint8_t> buf(static_cast<size_t>(sz));
  ifs.seekg(0);
  ifs.read(reinterpret_cast<char*>(buf.data()), sz);
  return buf;
}

}  // namespace

PropertyInspectorWidget::PropertyInspectorWidget(iota::model::Project* project,
                                                 iota::editor_core::ElementSelection* selection,
                                                 QWidget* parent)
    : QWidget(parent), project_(project), selection_(selection) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(4);

  auto* filterRow = new QHBoxLayout();
  filterEdit_ = new QLineEdit(this);
  filterEdit_->setPlaceholderText(QStringLiteral("Filter properties..."));
  filterEdit_->setClearButtonEnabled(true);
  connect(filterEdit_, &QLineEdit::textChanged, this, [this]() { rebuild(); });
  filterRow->addWidget(filterEdit_, 1);

  showHiddenCheck_ = new QCheckBox(QStringLiteral("Hidden"), this);
  connect(showHiddenCheck_, &QCheckBox::toggled, this, [this]() { rebuild(); });
  filterRow->addWidget(showHiddenCheck_);
  root->addLayout(filterRow);

  scrollArea_ = new QScrollArea(this);
  scrollArea_->setWidgetResizable(true);
  scrollArea_->setFrameShape(QFrame::NoFrame);
  root->addWidget(scrollArea_, 1);

  diagLabel_ = new QLabel(this);
  diagLabel_->setWordWrap(true);
  diagLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  auto* diagWrap = makeCollapsibleSection(QStringLiteral("Session / GPU Info"), {}, false, diagLabel_, this);
  root->addWidget(diagWrap);
}

void PropertyInspectorWidget::setProject(iota::model::Project* project) {
  project_ = project;
  rebuild();
}

void PropertyInspectorWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  for (auto* scrub : findChildren<ScrubSpinBox*>()) {
    scrub->setSurfaceTokens(tokens_);
  }
}

void PropertyInspectorWidget::setDiagnosticsText(const QString& html) {
  diagnosticsHtml_ = html;
  if (diagLabel_) {
    diagLabel_->setText(html);
  }
}

void PropertyInspectorWidget::setCurrentLocalTime(double localSec, int targetFps) noexcept {
  currentLocalTimeSec_ = std::max(0.0, localSec);
  targetFps_ = std::clamp(targetFps, 15, 120);
}

void PropertyInspectorWidget::autoKeyIfArmed(const std::string& key) {
  if (!allowAutoKey_ || !project_ || activeBagCompIdx_ < 0 ||
      activeBagCompIdx_ >= static_cast<int>(project_->compositions.size())) {
    return;
  }
  if (!iota::model::findKeyframeTrack(project_->desktopTracks, activeBagCompIdx_, activeBagElemIdx_, key)) {
    return;
  }
  auto& comp = project_->compositions[static_cast<size_t>(activeBagCompIdx_)];
  iota::model::PropertyBag* bag = nullptr;
  if (activeBagElemIdx_ < 0) {
    bag = &comp.props;
  } else if (activeBagElemIdx_ < static_cast<int>(comp.elements.size())) {
    bag = &comp.elements[static_cast<size_t>(activeBagElemIdx_)].props;
  }
  if (!bag) return;
  iota::model::KeyframeValueType vt = iota::model::KeyframeValueType::Float;
  const auto val = iota::model::readPropertyAsKeyframeValue(*bag, key, &vt);
  const double tol = iota::model::keyframeTimeToleranceForFps(static_cast<double>(targetFps_));
  iota::model::upsertKeyframePreservingEasing(
      project_->desktopTracks, activeBagCompIdx_, activeBagElemIdx_, key, vt,
      currentLocalTimeSec_, val, tol);
}

void PropertyInspectorWidget::importAssetIntoEntry(iota::model::PropertyEntry& entry,
                                                   const QString& key,
                                                   bool shaderFilter) {
  if (!project_) return;
  const QString filter = shaderFilter
                             ? QStringLiteral("Shaders (*.glsl *.frag *.vert *.fsh *.vsh *.fs *.vs);;All Files (*)")
                             : QStringLiteral("Assets (*.png *.jpg *.jpeg *.bmp *.obj *.glb *.gltf);;All Files (*)");
  const QString chosen = QFileDialog::getOpenFileName(this, QStringLiteral("Import Asset"), QString(), filter);
  if (chosen.isEmpty()) return;
  const auto path = iota::core::pathFromUtf8(chosen.toStdString());
  auto bytes = readFileBytes(path);
  if (bytes.empty()) return;
  const std::string fname = iota::core::pathFilenameUtf8(path);
  project_->localAssets[fname] = std::move(bytes);
  entry.value = std::string("local:") + fname;
  Q_EMIT propertyModified(false, QStringLiteral("Import Asset: ") + key, true, false);
  rebuild();
}

void PropertyInspectorWidget::buildPresetRow(
    QVBoxLayout* layout,
    std::span<const iota::editor_core::InspectorPresetInfo> presets,
    bool isCompositionHdr,
    QWidget* parent) {
  if (presets.empty()) return;
  auto* label = new QLabel(isCompositionHdr ? QStringLiteral("HDR Presets:") : QStringLiteral("Presets:"), parent);
  layout->addWidget(label);

  auto* gridHost = new QWidget(parent);
  auto* grid = new QGridLayout(gridHost);
  grid->setContentsMargins(0, 0, 0, 0);
  grid->setSpacing(3);
  constexpr int kCols = 2;
  for (size_t i = 0; i < presets.size(); ++i) {
    const auto p = presets[i];
    auto* btn = new QPushButton(QString::fromUtf8(p.label.data(), static_cast<qsizetype>(p.label.size())), gridHost);
    btn->setToolTip(QString::fromUtf8(p.label.data(), static_cast<qsizetype>(p.label.size())));
    connect(btn, &QPushButton::clicked, this, [this, p, isCompositionHdr]() {
      if (!project_ || !selection_) return;
      const int ci = selection_->primaryCompIdx;
      if (ci < 0 || ci >= static_cast<int>(project_->compositions.size())) return;
      auto& comp = project_->compositions[static_cast<size_t>(ci)];
      const QString lbl = QString::fromUtf8(p.editLabelPrefix.data(), static_cast<qsizetype>(p.editLabelPrefix.size())) +
                          QString::fromUtf8(p.label.data(), static_cast<qsizetype>(p.label.size()));
      if (isCompositionHdr) {
        if (iota::editor_core::applyCompositionHdrPreset(comp, p.id)) {
          Q_EMIT propertyModified(false, lbl, false, false);
          rebuild();
        }
      } else {
        const int ei = selection_->primaryElemIdx;
        if (ei >= 0 && ei < static_cast<int>(comp.elements.size())) {
          bool resetSim = false;
          if (iota::editor_core::applyElementInspectorPreset(comp.elements[static_cast<size_t>(ei)], p.id, &resetSim)) {
            Q_EMIT propertyModified(false, lbl, false, resetSim);
            rebuild();
          }
        }
      }
    });
    grid->addWidget(btn, static_cast<int>(i / kCols), static_cast<int>(i % kCols));
  }
  layout->addWidget(gridHost);
}

QWidget* PropertyInspectorWidget::buildInlineEffectStack(const QString& title,
                                                         std::vector<iota::model::Element>& fxList,
                                                         QWidget* parent) {
  auto* body = new QWidget(parent);
  auto* vbox = new QVBoxLayout(body);
  vbox->setContentsMargins(4, 2, 0, 2);
  vbox->setSpacing(4);

  auto* addBtn = new QPushButton(QStringLiteral("+ Add Effect"), body);
  auto* addMenu = new QMenu(addBtn);
  for (iota::model::ElementType fxType : iota::model::addableEffectTypes()) {
    const std::string name(iota::model::elementTypeToString(fxType));
    auto* act = addMenu->addAction(QString::fromStdString(name));
    connect(act, &QAction::triggered, this, [this, &fxList, fxType, name]() {
      if (!project_) return;
      iota::editor_core::addInlineEffect(*project_, fxList, fxType);
      Q_EMIT propertyModified(false, QStringLiteral("Add Effect: ") + QString::fromStdString(name), false, false);
      rebuild();
    });
  }
  addBtn->setMenu(addMenu);
  vbox->addWidget(addBtn, 0, Qt::AlignLeft);

  for (int fi = 0; fi < static_cast<int>(fxList.size()); ++fi) {
    auto& fx = fxList[static_cast<size_t>(fi)];
    auto* card = new QGroupBox(body);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(6, 4, 6, 4);
    cardLayout->setSpacing(3);

    auto* row = new QHBoxLayout();
    auto* enCheck = new QCheckBox(card);
    enCheck->setChecked(fx.props.getBool("visible", true));
    connect(enCheck, &QCheckBox::toggled, this, [this, &fxList, fi](bool checked) {
      iota::editor_core::setInlineEffectEnabled(fxList, fi, checked);
      Q_EMIT propertyModified(false, checked ? QStringLiteral("Enable Effect") : QStringLiteral("Disable Effect"), false, false);
    });
    row->addWidget(enCheck);

    auto* titleLbl = new QLabel(QString::fromStdString(fx.displayName + " [" + fx.typeName + "]"), card);
    QFont tf = titleLbl->font();
    tf.setBold(true);
    titleLbl->setFont(tf);
    row->addWidget(titleLbl, 1);

    auto* upBtn = new QPushButton(QStringLiteral("^"), card);
    upBtn->setFixedWidth(24);
    upBtn->setEnabled(fi > 0);
    connect(upBtn, &QPushButton::clicked, this, [this, &fxList, fi]() {
      if (iota::editor_core::moveInlineEffect(fxList, fi, fi - 1)) {
        Q_EMIT propertyModified(false, QStringLiteral("Reorder Effect"), false, false);
        rebuild();
      }
    });
    row->addWidget(upBtn);

    auto* dnBtn = new QPushButton(QStringLiteral("v"), card);
    dnBtn->setFixedWidth(24);
    dnBtn->setEnabled(fi + 1 < static_cast<int>(fxList.size()));
    connect(dnBtn, &QPushButton::clicked, this, [this, &fxList, fi]() {
      if (iota::editor_core::moveInlineEffect(fxList, fi, fi + 1)) {
        Q_EMIT propertyModified(false, QStringLiteral("Reorder Effect"), false, false);
        rebuild();
      }
    });
    row->addWidget(dnBtn);

    auto* rmBtn = new QPushButton(QStringLiteral("X"), card);
    rmBtn->setFixedWidth(24);
    connect(rmBtn, &QPushButton::clicked, this, [this, &fxList, fi]() {
      if (iota::editor_core::removeInlineEffect(fxList, fi)) {
        Q_EMIT propertyModified(false, QStringLiteral("Remove Effect"), false, false);
        rebuild();
      }
    });
    row->addWidget(rmBtn);
    cardLayout->addLayout(row);

    auto* propsWidget = buildPropertyBagWidget(fx.props, fx.type, card);
    cardLayout->addWidget(makeCollapsibleSection(QStringLiteral("Properties"), {}, false, propsWidget, card));
    vbox->addWidget(card);
  }

  return makeCollapsibleSection(QStringLiteral("%1 (%2)").arg(title).arg(fxList.size()),
                                {}, !fxList.empty(), body, parent);
}

QWidget* PropertyInspectorWidget::buildFieldEditor(iota::model::ElementType ownerType,
                                                   const std::string& key,
                                                   iota::model::PropertyEntry& entry,
                                                   const iota::model::ParsedTypeSpec& spec,
                                                   QWidget* parent,
                                                   int depth) {
  using iota::model::PropertyTypeTag;

  const QString qKey = QString::fromStdString(key);
  const QString disp = QString::fromStdString(iota::model::formatPropertyDisplayName(ownerType, key));

  switch (spec.tag) {
    case PropertyTypeTag::Bool:
    case PropertyTypeTag::ProBool: {
      auto* cb = new QCheckBox(parent);
      cb->setChecked(readEntryBool(entry));
      connect(cb, &QCheckBox::toggled, this, [this, &entry, key, disp](bool checked) {
        entry.value = static_cast<int64_t>(checked ? 1 : 0);
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(false, QStringLiteral("Toggle ") + disp, false, false);
      });
      return cb;
    }

    case PropertyTypeTag::Int:
    case PropertyTypeTag::HiddenInt: {
      auto* sb = new ScrubSpinBox(parent);
      sb->setSurfaceTokens(tokens_);
      sb->setIntegerMode(true);
      sb->setRange(spec.hasBounds ? spec.minVal : -1e6, spec.hasBounds ? spec.maxVal : 1e6, spec.hasBounds);
      sb->setStep(1.0);
      sb->setValue(readEntryDouble(entry), false);
      connect(sb, &ScrubSpinBox::valueChanged, this, [this, &entry, key, disp](double v) {
        entry.value = static_cast<int64_t>(std::llround(v));
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(true, QStringLiteral("Edit ") + disp, false, false);
      });
      connect(sb, &ScrubSpinBox::editCommitted, this, [this, &entry, key, disp](double v) {
        entry.value = static_cast<int64_t>(std::llround(v));
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(false, QStringLiteral("Edit ") + disp, false, false);
      });
      return sb;
    }

    case PropertyTypeTag::Float: {
      auto* sb = new ScrubSpinBox(parent);
      sb->setSurfaceTokens(tokens_);
      sb->setRange(spec.hasBounds ? spec.minVal : -1e6, spec.hasBounds ? spec.maxVal : 1e6, spec.hasBounds);
      sb->setStep(spec.hasBounds ? std::max(0.001, (spec.maxVal - spec.minVal) / 200.0) : 0.01);
      sb->setDecimals(3);
      sb->setValue(readEntryDouble(entry), false);
      connect(sb, &ScrubSpinBox::valueChanged, this, [this, &entry, key, disp](double v) {
        entry.value = v;
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(true, QStringLiteral("Edit ") + disp, false, false);
      });
      connect(sb, &ScrubSpinBox::editCommitted, this, [this, &entry, key, disp](double v) {
        entry.value = v;
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(false, QStringLiteral("Edit ") + disp, false, false);
      });
      return sb;
    }

    case PropertyTypeTag::Vec2f: {
      auto* rowW = new QWidget(parent);
      auto* h = new QHBoxLayout(rowW);
      h->setContentsMargins(0, 0, 0, 0);
      h->setSpacing(3);
      auto cur = iota::core::parseF2(readEntryString(entry)).value_or(iota::core::Vec2{});
      auto* sx = new ScrubSpinBox(rowW);
      auto* sy = new ScrubSpinBox(rowW);
      for (auto* s : {sx, sy}) {
        s->setSurfaceTokens(tokens_);
        s->setRange(spec.hasBounds ? spec.minVal : -1e5, spec.hasBounds ? spec.maxVal : 1e5, spec.hasBounds);
        s->setStep(spec.hasBounds ? std::max(0.001, (spec.maxVal - spec.minVal) / 200.0) : 0.01);
        s->setDecimals(3);
      }
      sx->setValue(cur.x, false);
      sy->setValue(cur.y, false);
      auto applyVec = [this, &entry, key, sx, sy, disp](bool live) {
        entry.value = iota::core::formatF2({static_cast<float>(sx->value()), static_cast<float>(sy->value())});
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(live, QStringLiteral("Edit ") + disp, false, false);
      };
      connect(sx, &ScrubSpinBox::valueChanged, this, [applyVec](double) { applyVec(true); });
      connect(sy, &ScrubSpinBox::valueChanged, this, [applyVec](double) { applyVec(true); });
      connect(sx, &ScrubSpinBox::editCommitted, this, [applyVec](double) { applyVec(false); });
      connect(sy, &ScrubSpinBox::editCommitted, this, [applyVec](double) { applyVec(false); });
      h->addWidget(sx);
      h->addWidget(sy);
      return rowW;
    }

    case PropertyTypeTag::Vec3f: {
      auto* rowW = new QWidget(parent);
      auto* h = new QHBoxLayout(rowW);
      h->setContentsMargins(0, 0, 0, 0);
      h->setSpacing(2);
      auto cur = iota::core::parseF3(readEntryString(entry)).value_or(iota::core::Vec3{});
      auto* sx = new ScrubSpinBox(rowW);
      auto* sy = new ScrubSpinBox(rowW);
      auto* sz = new ScrubSpinBox(rowW);
      for (auto* s : {sx, sy, sz}) {
        s->setSurfaceTokens(tokens_);
        s->setRange(spec.hasBounds ? spec.minVal : -1e5, spec.hasBounds ? spec.maxVal : 1e5, spec.hasBounds);
        s->setStep(spec.hasBounds ? std::max(0.001, (spec.maxVal - spec.minVal) / 200.0) : 0.01);
        s->setDecimals(2);
      }
      sx->setValue(cur.x, false);
      sy->setValue(cur.y, false);
      sz->setValue(cur.z, false);
      auto applyVec = [this, &entry, key, sx, sy, sz, disp](bool live) {
        entry.value = iota::core::formatF3(
            {static_cast<float>(sx->value()), static_cast<float>(sy->value()), static_cast<float>(sz->value())});
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(live, QStringLiteral("Edit ") + disp, false, false);
      };
      for (auto* s : {sx, sy, sz}) {
        connect(s, &ScrubSpinBox::valueChanged, this, [applyVec](double) { applyVec(true); });
        connect(s, &ScrubSpinBox::editCommitted, this, [applyVec](double) { applyVec(false); });
      }
      h->addWidget(sx);
      h->addWidget(sy);
      h->addWidget(sz);
      return rowW;
    }

    case PropertyTypeTag::Quat: {
      auto* rowW = new QWidget(parent);
      auto* h = new QHBoxLayout(rowW);
      h->setContentsMargins(0, 0, 0, 0);
      h->setSpacing(2);
      const auto q = iota::core::parseQuat(readEntryString(entry)).value_or(iota::core::Quat::identity()).normalized();
      const auto ypr = q.toEulerYprDeg();
      auto* sYaw = new ScrubSpinBox(rowW);
      auto* sPitch = new ScrubSpinBox(rowW);
      auto* sRoll = new ScrubSpinBox(rowW);
      for (auto* s : {sYaw, sPitch, sRoll}) {
        s->setSurfaceTokens(tokens_);
        s->setRange(-180.0, 180.0, true);
        s->setStep(0.5);
        s->setDecimals(1);
        s->setSuffix(QStringLiteral("°"));
      }
      sYaw->setValue(ypr.x, false);
      sPitch->setValue(ypr.y, false);
      sRoll->setValue(ypr.z, false);
      auto applyQuat = [this, &entry, key, sYaw, sPitch, sRoll, disp](bool live) {
        const auto next = iota::core::Quat::fromEulerYprDeg(
            static_cast<float>(sYaw->value()),
            static_cast<float>(sPitch->value()),
            static_cast<float>(sRoll->value()));
        entry.value = iota::core::formatQuat(next.normalized());
        autoKeyIfArmed(key);
        Q_EMIT propertyModified(live, QStringLiteral("Edit ") + disp, false, false);
      };
      for (auto* s : {sYaw, sPitch, sRoll}) {
        connect(s, &ScrubSpinBox::valueChanged, this, [applyQuat](double) { applyQuat(true); });
        connect(s, &ScrubSpinBox::editCommitted, this, [applyQuat](double) { applyQuat(false); });
      }
      h->addWidget(sYaw);
      h->addWidget(sPitch);
      h->addWidget(sRoll);
      return rowW;
    }

    case PropertyTypeTag::ColorRgb:
    case PropertyTypeTag::ColorRgba:
    case PropertyTypeTag::ColorRgbHl: {
      const bool hasAlpha = (spec.tag == PropertyTypeTag::ColorRgba);
      int32_t argb = static_cast<int32_t>(readEntryDouble(entry, static_cast<double>(0xFFFFFFFFu)));
      const auto rgba = iota::core::ColorRgba::fromArgbInt32(argb);
      QColor qc(rgba.r, rgba.g, rgba.b, hasAlpha ? rgba.a : 255);
      auto* btn = new QPushButton(parent);
      btn->setStyleSheet(qColorStyleSheet(qc));
      btn->setText(qc.name(hasAlpha ? QColor::HexArgb : QColor::HexRgb));
      connect(btn, &QPushButton::clicked, this, [this, btn, &entry, hasAlpha, disp]() {
        const auto cur = iota::core::ColorRgba::fromArgbInt32(
            static_cast<int32_t>(readEntryDouble(entry, static_cast<double>(0xFFFFFFFFu))));
        QColor initial(cur.r, cur.g, cur.b, hasAlpha ? cur.a : 255);
        QColor chosen = QColorDialog::getColor(
            initial, this, QStringLiteral("Pick ") + disp,
            hasAlpha ? QColorDialog::ShowAlphaChannel : QColorDialog::ColorDialogOptions());
        if (!chosen.isValid()) return;
        iota::core::ColorRgba next{
            static_cast<uint8_t>(chosen.red()),
            static_cast<uint8_t>(chosen.green()),
            static_cast<uint8_t>(chosen.blue()),
            static_cast<uint8_t>(hasAlpha ? chosen.alpha() : 255)};
        entry.value = static_cast<int64_t>(next.toArgbInt32());
        btn->setStyleSheet(qColorStyleSheet(chosen));
        btn->setText(chosen.name(hasAlpha ? QColor::HexArgb : QColor::HexRgb));
        Q_EMIT propertyModified(false, QStringLiteral("Edit ") + disp, false, false);
      });
      return btn;
    }

    case PropertyTypeTag::ColorHsla4f:
    case PropertyTypeTag::ColorHslaAlpha4f: {
      const bool hasAlpha = (spec.tag == PropertyTypeTag::ColorHslaAlpha4f);
      const auto hsla = iota::core::parseHsla4f(readEntryString(entry)).value_or(iota::core::ColorHslaNorm{});
      QColor qc = QColor::fromHslF(std::clamp(hsla.h, 0.0f, 1.0f),
                                  std::clamp(hsla.s, 0.0f, 1.0f),
                                  std::clamp(hsla.l, 0.0f, 1.0f),
                                  hasAlpha ? std::clamp(hsla.a, 0.0f, 1.0f) : 1.0f);
      auto* btn = new QPushButton(parent);
      btn->setStyleSheet(qColorStyleSheet(qc));
      btn->setText(qc.name(hasAlpha ? QColor::HexArgb : QColor::HexRgb));
      connect(btn, &QPushButton::clicked, this, [this, btn, &entry, hasAlpha, disp]() {
        const auto cur = iota::core::parseHsla4f(readEntryString(entry)).value_or(iota::core::ColorHslaNorm{});
        QColor initial = QColor::fromHslF(std::clamp(cur.h, 0.0f, 1.0f),
                                          std::clamp(cur.s, 0.0f, 1.0f),
                                          std::clamp(cur.l, 0.0f, 1.0f),
                                          hasAlpha ? std::clamp(cur.a, 0.0f, 1.0f) : 1.0f);
        QColor chosen = QColorDialog::getColor(
            initial, this, QStringLiteral("Pick ") + disp,
            hasAlpha ? QColorDialog::ShowAlphaChannel : QColorDialog::ColorDialogOptions());
        if (!chosen.isValid()) return;
        float h = 0.0f, s = 0.0f, l = 0.0f, a = 1.0f;
        chosen.getHslF(&h, &s, &l, &a);
        if (h < 0.0f) h = 0.0f;
        entry.value = iota::core::formatHsla4f({h, s, l, hasAlpha ? a : 1.0f});
        btn->setStyleSheet(qColorStyleSheet(chosen));
        btn->setText(chosen.name(hasAlpha ? QColor::HexArgb : QColor::HexRgb));
        Q_EMIT propertyModified(false, QStringLiteral("Edit ") + disp, false, false);
      });
      return btn;
    }

    case PropertyTypeTag::Select: {
      auto* combo = new QComboBox(parent);
      for (const auto& c : spec.choices) {
        combo->addItem(QString::fromStdString(c));
      }
      const QString cur = QString::fromStdString(readEntryString(entry));
      const int idx = combo->findText(cur);
      if (idx >= 0) combo->setCurrentIndex(idx);
      else if (!cur.isEmpty()) {
        combo->addItem(cur);
        combo->setCurrentIndex(combo->count() - 1);
      }
      connect(combo, &QComboBox::currentTextChanged, this, [this, &entry, disp](const QString& txt) {
        entry.value = txt.toStdString();
        Q_EMIT propertyModified(false, QStringLiteral("Select ") + disp, false, false);
      });
      return combo;
    }

    case PropertyTypeTag::Child: {
      auto* wrap = new QWidget(parent);
      auto* vbox = new QVBoxLayout(wrap);
      vbox->setContentsMargins(0, 0, 0, 0);
      vbox->setSpacing(2);

      if (!spec.choices.empty()) {
        auto* combo = new QComboBox(wrap);
        for (const auto& c : spec.choices) {
          combo->addItem(QString::fromStdString(c));
        }
        const QString cur = QString::fromStdString(readEntryString(entry));
        const int idx = combo->findText(cur);
        if (idx >= 0) combo->setCurrentIndex(idx);
        connect(combo, &QComboBox::currentTextChanged, this, [this, &entry, key, disp](const QString& txt) {
          const std::string chosen = txt.toStdString();
          entry.value = chosen;
          iota::model::seedVariantChildren(entry, key, chosen);
          Q_EMIT propertyModified(false, QStringLiteral("Change ") + disp, false, false);
          rebuild();
        });
        vbox->addWidget(combo);
      }

      if (!entry.children.empty() && depth < 4) {
        auto* childHost = new QWidget(wrap);
        auto* form = new QFormLayout(childHost);
        form->setContentsMargins(10, 2, 0, 2);
        form->setSpacing(3);
        for (auto& ch : entry.children) {
          const auto chSpec = iota::model::parseTypeTag(ch.entry.typeTag);
          if (chSpec.tag == PropertyTypeTag::HiddenInt && !showHiddenCheck_->isChecked()) continue;
          const QString chDisp = QString::fromStdString(iota::model::formatPropertyDisplayName(ownerType, ch.key));
          auto* ed = buildFieldEditor(ownerType, ch.key, ch.entry, chSpec, childHost, depth + 1);
          ed->setToolTip(formatPropertyTooltip(ownerType, ch.key, ch.entry));
          form->addRow(chDisp, ed);
        }
        vbox->addWidget(childHost);
      }
      return wrap;
    }

    case PropertyTypeTag::DynamicGroup: {
      auto* childHost = new QWidget(parent);
      auto* form = new QFormLayout(childHost);
      form->setContentsMargins(8, 2, 0, 2);
      form->setSpacing(3);
      for (auto& ch : entry.children) {
        const auto chSpec = iota::model::parseTypeTag(ch.entry.typeTag);
        if (chSpec.tag == PropertyTypeTag::HiddenInt && !showHiddenCheck_->isChecked()) continue;
        const QString chDisp = QString::fromStdString(iota::model::formatPropertyDisplayName(ownerType, ch.key));
        auto* ed = buildFieldEditor(ownerType, ch.key, ch.entry, chSpec, childHost, depth + 1);
        form->addRow(chDisp, ed);
      }
      return makeCollapsibleSection(disp, {}, false, childHost, parent);
    }

    case PropertyTypeTag::CodeText: {
      auto* edit = new QPlainTextEdit(parent);
      edit->setMaximumHeight(90);
      edit->setPlainText(QString::fromStdString(readEntryString(entry)));
      QFont mf = edit->font();
      mf.setStyleHint(QFont::Monospace);
      edit->setFont(mf);
      auto* applyBtn = new QPushButton(QStringLiteral("Apply"), parent);
      connect(applyBtn, &QPushButton::clicked, this, [this, edit, &entry, disp]() {
        entry.value = edit->toPlainText().toStdString();
        Q_EMIT propertyModified(false, QStringLiteral("Edit ") + disp, false, false);
      });
      auto* wrap = new QWidget(parent);
      auto* v = new QVBoxLayout(wrap);
      v->setContentsMargins(0, 0, 0, 0);
      v->setSpacing(2);
      v->addWidget(edit);
      v->addWidget(applyBtn, 0, Qt::AlignRight);
      return wrap;
    }

    case PropertyTypeTag::Image:
    case PropertyTypeTag::ParticleImage:
    case PropertyTypeTag::Asset:
    case PropertyTypeTag::ProAsset: {
      auto* rowW = new QWidget(parent);
      auto* h = new QHBoxLayout(rowW);
      h->setContentsMargins(0, 0, 0, 0);
      h->setSpacing(3);
      auto* combo = new QComboBox(rowW);
      combo->setEditable(true);
      for (const auto& c : spec.choices) {
        combo->addItem(QString::fromStdString(c));
      }
      combo->addItem(QStringLiteral("composition:0"));
      if (project_) {
        for (const auto& comp : project_->compositions) {
          if (!comp.id.empty()) {
            combo->addItem(QString::fromStdString(iota::model::formatCompIdUri(comp.id)));
          }
        }
        for (const auto& [name, bytes] : project_->localAssets) {
          (void)bytes;
          combo->addItem(QStringLiteral("local:") + QString::fromStdString(name));
        }
      }
      combo->setCurrentText(QString::fromStdString(readEntryString(entry)));
      connect(combo, &QComboBox::currentTextChanged, this, [this, &entry, disp](const QString& txt) {
        entry.value = txt.toStdString();
        Q_EMIT propertyModified(false, QStringLiteral("Set ") + disp, false, false);
      });
      h->addWidget(combo, 1);

      auto* impBtn = new QPushButton(QStringLiteral("..."), rowW);
      impBtn->setFixedWidth(28);
      impBtn->setToolTip(QStringLiteral("Import asset into project"));
      connect(impBtn, &QPushButton::clicked, this, [this, &entry, qKey]() {
        importAssetIntoEntry(entry, qKey, false);
      });
      h->addWidget(impBtn);
      return rowW;
    }

    case PropertyTypeTag::MVarFloat:
    case PropertyTypeTag::MVarVec2f: {
      auto* wrap = new QWidget(parent);
      auto* vbox = new QVBoxLayout(wrap);
      vbox->setContentsMargins(0, 0, 0, 0);
      vbox->setSpacing(2);
      auto mvar = readEntryMVar(entry);
      const auto& modes = iota::model::allMeasureWhatModes();
      const float lo = spec.hasBounds ? spec.minVal : -5.0f;
      const float hi = spec.hasBounds ? spec.maxVal : 5.0f;

      for (size_t si = 0; si < mvar.slots.size(); ++si) {
        const auto& sl = mvar.slots[si];
        auto* rowW = new QWidget(wrap);
        auto* h = new QHBoxLayout(rowW);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(2);

        auto* modeCombo = new QComboBox(rowW);
        for (const auto& m : modes) {
          modeCombo->addItem(QString::fromUtf8(m.data(), static_cast<qsizetype>(m.size())));
        }
        modeCombo->setCurrentText(QString::fromStdString(sl.measureWhat));
        connect(modeCombo, &QComboBox::currentTextChanged, this, [this, &entry, si, disp](const QString& txt) {
          auto cur = readEntryMVar(entry);
          if (si < cur.slots.size()) {
            cur.slots[si].measureWhat = txt.toStdString();
            writeEntryMVar(entry, cur);
            Q_EMIT propertyModified(false, QStringLiteral("Edit ") + disp, false, false);
          }
        });
        h->addWidget(modeCombo, 2);

        auto* sa = new ScrubSpinBox(rowW);
        auto* sb = new ScrubSpinBox(rowW);
        for (auto* s : {sa, sb}) {
          s->setSurfaceTokens(tokens_);
          s->setRange(lo, hi, spec.hasBounds);
          s->setStep(0.01);
          s->setDecimals(2);
        }
        sa->setValue(sl.a, false);
        sb->setValue(sl.b, false);
        auto writeSlotAB = [this, &entry, si, sa, sb, disp](bool live) {
          auto cur = readEntryMVar(entry);
          if (si < cur.slots.size()) {
            cur.slots[si].a = static_cast<float>(sa->value());
            cur.slots[si].b = static_cast<float>(sb->value());
            writeEntryMVar(entry, cur);
            Q_EMIT propertyModified(live, QStringLiteral("Edit ") + disp, false, false);
          }
        };
        connect(sa, &ScrubSpinBox::valueChanged, this, [writeSlotAB](double) { writeSlotAB(true); });
        connect(sb, &ScrubSpinBox::valueChanged, this, [writeSlotAB](double) { writeSlotAB(true); });
        connect(sa, &ScrubSpinBox::editCommitted, this, [writeSlotAB](double) { writeSlotAB(false); });
        connect(sb, &ScrubSpinBox::editCommitted, this, [writeSlotAB](double) { writeSlotAB(false); });
        h->addWidget(sa, 1);
        h->addWidget(sb, 1);

        if (mvar.slots.size() > 1) {
          auto* rm = new QPushButton(QStringLiteral("x"), rowW);
          rm->setFixedWidth(20);
          connect(rm, &QPushButton::clicked, this, [this, &entry, si, disp]() {
            auto cur = readEntryMVar(entry);
            if (si < cur.slots.size() && cur.slots.size() > 1) {
              cur.slots.erase(cur.slots.begin() + static_cast<ptrdiff_t>(si));
              writeEntryMVar(entry, cur);
              Q_EMIT propertyModified(false, QStringLiteral("Remove Slot: ") + disp, false, false);
              rebuild();
            }
          });
          h->addWidget(rm);
        }
        vbox->addWidget(rowW);
      }

      if (!entry.findChild("measureWhat")) {
        auto* addSlot = new QPushButton(QStringLiteral("+ Slot"), wrap);
        connect(addSlot, &QPushButton::clicked, this, [this, &entry, disp]() {
          auto cur = readEntryMVar(entry);
          cur.slots.push_back({"Constant", 0.0f, 0.0f});
          writeEntryMVar(entry, cur);
          Q_EMIT propertyModified(false, QStringLiteral("Add Slot: ") + disp, false, false);
          rebuild();
        });
        vbox->addWidget(addSlot, 0, Qt::AlignLeft);
      }
      return wrap;
    }

    case PropertyTypeTag::Text:
    case PropertyTypeTag::ProText:
    default: {
      auto* edit = new QLineEdit(parent);
      edit->setText(QString::fromStdString(readEntryString(entry)));
      connect(edit, &QLineEdit::editingFinished, this, [this, edit, &entry, disp]() {
        const std::string next = edit->text().toStdString();
        if (next != readEntryString(entry)) {
          entry.value = next;
          Q_EMIT propertyModified(false, QStringLiteral("Edit ") + disp, false, false);
        }
      });
      return edit;
    }
  }
}

QWidget* PropertyInspectorWidget::buildPropertyBagWidget(iota::model::PropertyBag& bag,
                                                         iota::model::ElementType ownerType,
                                                         QWidget* parent) {
  auto* host = new QWidget(parent);
  auto* vbox = new QVBoxLayout(host);
  vbox->setContentsMargins(0, 0, 0, 0);
  vbox->setSpacing(4);

  const std::string filterStr = filterEdit_ ? filterEdit_->text().trimmed().toStdString() : std::string{};
  const bool showHidden = showHiddenCheck_ && showHiddenCheck_->isChecked();
  const auto groups = iota::editor_core::buildPropertySchema(bag, ownerType, {showHidden, filterStr});

  if (groups.empty()) {
    auto* empty = new QLabel(filterStr.empty() ? QStringLiteral("No editable properties.")
                                               : QStringLiteral("No matching properties."),
                             host);
    vbox->addWidget(empty);
    return host;
  }

  for (const auto& grp : groups) {
    auto* grpBody = new QWidget(host);
    auto* form = new QFormLayout(grpBody);
    form->setContentsMargins(4, 2, 2, 4);
    form->setSpacing(4);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    for (const auto& field : grp.fields) {
      if (!field.entry) continue;
      auto* rowLabelHost = new QWidget(grpBody);
      auto* rowLblLay = new QHBoxLayout(rowLabelHost);
      rowLblLay->setContentsMargins(0, 0, 0, 0);
      rowLblLay->setSpacing(3);

      if (allowAutoKey_ && project_ && activeBagCompIdx_ >= 0 && isKeyframeableTag(field.typeSpec.tag)) {
        const bool isArmed = iota::model::findKeyframeTrack(
                                 project_->desktopTracks, activeBagCompIdx_, activeBagElemIdx_, field.key) != nullptr;
        auto* sw = new QToolButton(rowLabelHost);
        sw->setCheckable(true);
        sw->setChecked(isArmed);
        sw->setFixedSize(18, 18);
        sw->setText(isArmed ? QStringLiteral("◆") : QStringLiteral("○"));
        sw->setToolTip(isArmed ? QStringLiteral("Stop animating (bake current value)")
                               : QStringLiteral("Animate property (add keyframe at playhead)"));
        const std::string fKey = field.key;
        const QString fDisp = QString::fromStdString(field.displayName);
        connect(sw, &QToolButton::toggled, this, [this, sw, fKey, fDisp](bool arm) {
          if (!project_ || activeBagCompIdx_ < 0 ||
              activeBagCompIdx_ >= static_cast<int>(project_->compositions.size())) return;
          auto& comp = project_->compositions[static_cast<size_t>(activeBagCompIdx_)];
          iota::model::PropertyBag* targetBag = nullptr;
          if (activeBagElemIdx_ < 0) targetBag = &comp.props;
          else if (activeBagElemIdx_ < static_cast<int>(comp.elements.size())) {
            targetBag = &comp.elements[static_cast<size_t>(activeBagElemIdx_)].props;
          }
          if (!targetBag) return;
          const double tol = iota::model::keyframeTimeToleranceForFps(static_cast<double>(targetFps_));
          if (arm) {
            iota::model::KeyframeValueType vt = iota::model::KeyframeValueType::Float;
            const auto val = iota::model::readPropertyAsKeyframeValue(*targetBag, fKey, &vt);
            iota::model::upsertKeyframePreservingEasing(
                project_->desktopTracks, activeBagCompIdx_, activeBagElemIdx_, fKey, vt,
                currentLocalTimeSec_, val, tol);
            sw->setText(QStringLiteral("◆"));
            Q_EMIT propertyModified(false, QStringLiteral("Animate ") + fDisp, false, false);
          } else {
            if (const auto* tr = iota::model::findKeyframeTrack(
                    project_->desktopTracks, activeBagCompIdx_, activeBagElemIdx_, fKey);
                tr && !tr->keyframes.empty()) {
              const auto baked = iota::model::evaluateKeyframeTrack(*tr, currentLocalTimeSec_);
              iota::model::applyKeyframeValueToPropertyBag(*targetBag, fKey, baked);
            }
            iota::model::removeKeyframeTrack(
                project_->desktopTracks, activeBagCompIdx_, activeBagElemIdx_, fKey);
            sw->setText(QStringLiteral("○"));
            Q_EMIT propertyModified(false, QStringLiteral("Clear Keyframes: ") + fDisp, false, false);
          }
        });
        rowLblLay->addWidget(sw);
      }

      auto* lbl = new QLabel(QString::fromStdString(field.displayName), rowLabelHost);
      lbl->setToolTip(formatPropertyTooltip(ownerType, field.key, *field.entry));
      rowLblLay->addWidget(lbl);
      auto* ed = buildFieldEditor(ownerType, field.key, *field.entry, field.typeSpec, grpBody, 0);
      ed->setToolTip(formatPropertyTooltip(ownerType, field.key, *field.entry));
      form->addRow(rowLabelHost, ed);
    }

    const QString tip = grp.summary.empty()
                            ? QString::fromStdString(grp.tag)
                            : QString::fromStdString(grp.summary);
    vbox->addWidget(makeCollapsibleSection(QString::fromStdString(grp.displayName), tip, true, grpBody, host));
  }
  return host;
}

void PropertyInspectorWidget::rebuild() {
  auto* nextRoot = new QWidget();
  auto* layout = new QVBoxLayout(nextRoot);
  layout->setContentsMargins(4, 4, 4, 8);
  layout->setSpacing(6);

  auto swapContentRoot = [this](QWidget* root) {
    const int oldScrollY = scrollArea_->verticalScrollBar() ? scrollArea_->verticalScrollBar()->value() : 0;
    if (QWidget* prev = scrollArea_->takeWidget()) {
      prev->hide();
      prev->deleteLater();
    }
    scrollArea_->setWidget(root);
    contentRoot_ = root;
    if (auto* vsb = scrollArea_->verticalScrollBar()) {
      vsb->setValue(std::min(oldScrollY, vsb->maximum()));
    }
  };

  if (!project_ || !selection_ || selection_->primaryCompIdx < 0 ||
      selection_->primaryCompIdx >= static_cast<int>(project_->compositions.size())) {
    layout->addWidget(new QLabel(QStringLiteral("Select a composition or layer in the Hierarchy."), nextRoot));
    layout->addStretch(1);
    swapContentRoot(nextRoot);
    return;
  }

  auto& comp = project_->compositions[static_cast<size_t>(selection_->primaryCompIdx)];
  const int ei = selection_->primaryElemIdx;
  const bool inspectingElem = (ei >= 0 && ei < static_cast<int>(comp.elements.size()));

  if (inspectingElem) {
    auto& el = comp.elements[static_cast<size_t>(ei)];
    auto* hdr = new QLabel(QStringLiteral("<b>%1</b> <span style='color:gray'>[%2]</span>")
                               .arg(QString::fromStdString(el.displayName).toHtmlEscaped())
                               .arg(QString::fromStdString(el.typeName).toHtmlEscaped()),
                           nextRoot);
    layout->addWidget(hdr);

    auto* nameEdit = new QLineEdit(QString::fromStdString(el.displayName), nextRoot);
    connect(nameEdit, &QLineEdit::editingFinished, this, [this, nameEdit, &el]() {
      const std::string next = nameEdit->text().trimmed().toStdString();
      if (!next.empty() && next != el.displayName) {
        el.displayName = next;
        Q_EMIT propertyModified(false, QStringLiteral("Rename Layer"), false, false);
      }
    });
    layout->addWidget(nameEdit);

    // Legacy property upgrade buttons
    auto addUpgradeBtn = [&](const QString& label, auto fn) {
      auto* btn = new QPushButton(label, nextRoot);
      connect(btn, &QPushButton::clicked, this, [this, label, fn, &el]() {
        fn(el);
        Q_EMIT propertyModified(false, label, false, false);
        rebuild();
      });
      layout->addWidget(btn);
    };
    if (el.type == iota::model::ElementType::AudioProvider) {
      if (iota::editor_core::needsAudioProviderTemporalUpgrade(el))
        addUpgradeBtn(QStringLiteral("Enable Attack/Release Smoothing"), iota::editor_core::upgradeAudioProviderTemporal);
      if (iota::editor_core::needsAudioProviderFreqSmoothUpgrade(el))
        addUpgradeBtn(QStringLiteral("Enable Frequency Smoothing"), iota::editor_core::upgradeAudioProviderFreqSmooth);
    } else if (el.type == iota::model::ElementType::Bars && iota::editor_core::needsBarsCurveHdrUpgrade(el)) {
      addUpgradeBtn(QStringLiteral("Enable Curve & HDR Controls"), iota::editor_core::upgradeBarsCurveHdr);
    } else if (el.type == iota::model::ElementType::Particles && iota::editor_core::needsParticlesParticular3DUpgrade(el)) {
      addUpgradeBtn(QStringLiteral("Enable Particular 3D Controls"), iota::editor_core::upgradeParticlesParticular3D);
    } else if (el.type == iota::model::ElementType::BlurEffect && iota::editor_core::needsBlurAdvancedUpgrade(el)) {
      addUpgradeBtn(QStringLiteral("Enable Advanced Blur Controls"), iota::editor_core::upgradeBlurAdvanced);
    } else if (el.type == iota::model::ElementType::MotionBlurEffect && iota::editor_core::needsMotionBlurAdvancedUpgrade(el)) {
      addUpgradeBtn(QStringLiteral("Enable Advanced Motion Blur Controls"), iota::editor_core::upgradeMotionBlurAdvanced);
    } else if ((el.type == iota::model::ElementType::Text ||
                el.type == iota::model::ElementType::StatText ||
                el.type == iota::model::ElementType::AppLogo) &&
               iota::editor_core::needsTextTypographyUpgrade(el)) {
      addUpgradeBtn(QStringLiteral("Enable Typography Controls"), iota::editor_core::upgradeTextTypography);
    }

    buildPresetRow(layout, iota::editor_core::elementInspectorPresets(el.type), false, nextRoot);

    if (el.type == iota::model::ElementType::SoundKeys) {
      auto* skBtn = new QPushButton(QStringLiteral("Open SoundKeys Panel"), nextRoot);
      connect(skBtn, &QPushButton::clicked, this, [this]() { Q_EMIT requestOpenSoundKeys(); });
      layout->addWidget(skBtn);
    }
    iota::model::ensureLayerOpacityProperty(el);
    allowAutoKey_ = false;
    layout->addWidget(buildInlineEffectStack(QStringLiteral("Layer Effects"), el.effects, nextRoot));
    activeBagCompIdx_ = selection_->primaryCompIdx;
    activeBagElemIdx_ = ei;
    allowAutoKey_ = true;
    layout->addWidget(buildPropertyBagWidget(el.props, el.type, nextRoot));
    allowAutoKey_ = false;
  } else {
    auto* hdr = new QLabel(QStringLiteral("<b>%1</b> <span style='color:gray'>[Composition]</span>")
                               .arg(QString::fromStdString(comp.displayName).toHtmlEscaped()),
                           nextRoot);
    layout->addWidget(hdr);

    auto* compForm = new QFormLayout();
    compForm->setSpacing(4);
    auto* nameEdit = new QLineEdit(QString::fromStdString(comp.displayName), nextRoot);
    connect(nameEdit, &QLineEdit::editingFinished, this, [this, nameEdit, &comp]() {
      const std::string next = nameEdit->text().trimmed().toStdString();
      if (!next.empty() && next != comp.displayName) {
        comp.displayName = next;
        Q_EMIT propertyModified(false, QStringLiteral("Rename Composition"), false, false);
      }
    });
    compForm->addRow(QStringLiteral("Name"), nameEdit);

    auto* envCombo = new QComboBox(nextRoot);
    envCombo->addItem(QStringLiteral("2D Framebuffer"));
    envCombo->addItem(QStringLiteral("360° Cubemap"));
    envCombo->setCurrentIndex(comp.environmentMode == "Cubemap360" ? 1 : 0);
    connect(envCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, &comp](int idx) {
      comp.environmentMode = (idx == 1) ? "Cubemap360" : "2D";
      Q_EMIT propertyModified(false, QStringLiteral("Change Render Space"), false, false);
      rebuild();
    });
    compForm->addRow(QStringLiteral("Render Space"), envCombo);

    if (comp.environmentMode == "Cubemap360") {
      auto* faceSb = new ScrubSpinBox(nextRoot);
      faceSb->setSurfaceTokens(tokens_);
      faceSb->setIntegerMode(true);
      faceSb->setRange(128, 2048, true);
      faceSb->setSuffix(QStringLiteral(" px"));
      faceSb->setValue(std::clamp(comp.cubemapFaceSize, 128, 2048), false);
      connect(faceSb, &ScrubSpinBox::editCommitted, this, [this, &comp](double v) {
        comp.cubemapFaceSize = std::clamp(static_cast<int>(std::llround(v)), 128, 2048);
        Q_EMIT propertyModified(false, QStringLiteral("Resize Cubemap Face"), false, false);
      });
      compForm->addRow(QStringLiteral("Face Size"), faceSb);
    }
    layout->addLayout(compForm);

    if (iota::editor_core::needsCompositionHdrUpgrade(comp)) {
      auto* upBtn = new QPushButton(QStringLiteral("Enable HDR & Bloom Controls"), nextRoot);
      connect(upBtn, &QPushButton::clicked, this, [this, &comp]() {
        iota::editor_core::upgradeCompositionHdr(comp);
        Q_EMIT propertyModified(false, QStringLiteral("Enable HDR & Bloom Controls"), false, false);
        rebuild();
      });
      layout->addWidget(upBtn);
    }

    buildPresetRow(layout, iota::editor_core::compositionHdrPresets(), true, nextRoot);
    allowAutoKey_ = false;
    layout->addWidget(buildInlineEffectStack(QStringLiteral("Composition Effects"), comp.effects, nextRoot));
    activeBagCompIdx_ = selection_->primaryCompIdx;
    activeBagElemIdx_ = -1;
    allowAutoKey_ = true;
    layout->addWidget(buildPropertyBagWidget(comp.props, iota::model::ElementType::Composition, nextRoot));
    allowAutoKey_ = false;
  }

  layout->addStretch(1);
  swapContentRoot(nextRoot);
}

}  // namespace iota::studio_qt
