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

#include "preferences_dialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

namespace iota::studio_qt {

namespace {
constexpr const char* kSettingsOrg = "ANM Labs";
constexpr const char* kSettingsApp = "Iota Studio";
}  // namespace

void StudioPreferences::load() {
  QSettings s(kSettingsOrg, kSettingsApp);
  defaultPreviewWidth = s.value(QStringLiteral("preview/defaultWidth"), 1280).toInt();
  defaultPreviewHeight = s.value(QStringLiteral("preview/defaultHeight"), 720).toInt();
  defaultTargetFps = s.value(QStringLiteral("preview/defaultFps"), 60).toInt();
  fxaaEnabled = s.value(QStringLiteral("preview/fxaa"), true).toBool();
  lowVramExportMode = s.value(QStringLiteral("export/lowVramMode"), false).toBool();
}

void StudioPreferences::save() const {
  QSettings s(kSettingsOrg, kSettingsApp);
  s.setValue(QStringLiteral("preview/defaultWidth"), defaultPreviewWidth);
  s.setValue(QStringLiteral("preview/defaultHeight"), defaultPreviewHeight);
  s.setValue(QStringLiteral("preview/defaultFps"), defaultTargetFps);
  s.setValue(QStringLiteral("preview/fxaa"), fxaaEnabled);
  s.setValue(QStringLiteral("export/lowVramMode"), lowVramExportMode);
}

PreferencesDialog::PreferencesDialog(ThemeManager& theme, StudioPreferences& prefs, QWidget* parent)
    : QDialog(parent), theme_(theme), prefs_(prefs) {
  setWindowTitle(QStringLiteral("Preferences"));
  resize(440, 340);

  auto* root = new QVBoxLayout(this);

  auto* appBox = new QGroupBox(QStringLiteral("Appearance"), this);
  auto* appForm = new QFormLayout(appBox);
  schemeCombo_ = new QComboBox(appBox);
  schemeCombo_->addItem(QStringLiteral("Follow System"));
  schemeCombo_->addItem(QStringLiteral("Iota Dark"));
  schemeCombo_->addItem(QStringLiteral("Iota Light"));
  schemeCombo_->setCurrentIndex(static_cast<int>(theme_.colorSchemeMode()));
  connect(schemeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
    theme_.setColorSchemeMode(static_cast<ColorSchemeMode>(idx));
    updateStyleNote();
  });
  appForm->addRow(QStringLiteral("Color Scheme"), schemeCombo_);

  styleCombo_ = new QComboBox(appBox);
  styleCombo_->addItem(QStringLiteral("System Native"));
  styleCombo_->addItem(QStringLiteral("Fusion"));
  styleCombo_->setCurrentIndex(static_cast<int>(theme_.widgetStyleMode()));
  connect(styleCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
    theme_.setWidgetStyleMode(static_cast<WidgetStyleMode>(idx));
    updateStyleNote();
  });
  appForm->addRow(QStringLiteral("Widget Style"), styleCombo_);

  styleNoteLabel_ = new QLabel(appBox);
  styleNoteLabel_->setWordWrap(true);
  appForm->addRow(QStringLiteral("Active Style"), styleNoteLabel_);
  root->addWidget(appBox);

  auto* prevBox = new QGroupBox(QStringLiteral("Preview && Export Defaults"), this);
  auto* prevForm = new QFormLayout(prevBox);
  widthSpin_ = new QSpinBox(prevBox);
  widthSpin_->setRange(64, 4096);
  widthSpin_->setValue(prefs_.defaultPreviewWidth);
  heightSpin_ = new QSpinBox(prevBox);
  heightSpin_->setRange(64, 4096);
  heightSpin_->setValue(prefs_.defaultPreviewHeight);
  auto* dimRow = new QHBoxLayout();
  dimRow->addWidget(widthSpin_);
  dimRow->addWidget(heightSpin_);
  prevForm->addRow(QStringLiteral("Default Resolution"), dimRow);

  fpsSpin_ = new QSpinBox(prevBox);
  fpsSpin_->setRange(15, 120);
  fpsSpin_->setValue(prefs_.defaultTargetFps);
  prevForm->addRow(QStringLiteral("Default FPS"), fpsSpin_);

  fxaaCheck_ = new QCheckBox(QStringLiteral("Enable FXAA in preview"), prevBox);
  fxaaCheck_->setChecked(prefs_.fxaaEnabled);
  prevForm->addRow(QString(), fxaaCheck_);

  lowVramCheck_ = new QCheckBox(QStringLiteral("Low-VRAM Export Mode (single GL context fallback)"), prevBox);
  lowVramCheck_->setChecked(prefs_.lowVramExportMode);
  prevForm->addRow(QString(), lowVramCheck_);
  root->addWidget(prevBox);

  auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  connect(btns, &QDialogButtonBox::accepted, this, [this]() {
    prefs_.defaultPreviewWidth = widthSpin_->value();
    prefs_.defaultPreviewHeight = heightSpin_->value();
    prefs_.defaultTargetFps = fpsSpin_->value();
    prefs_.fxaaEnabled = fxaaCheck_->isChecked();
    prefs_.lowVramExportMode = lowVramCheck_->isChecked();
    prefs_.save();
    accept();
  });
  connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
  root->addWidget(btns);

  updateStyleNote();
}

void PreferencesDialog::updateStyleNote() {
  if (!styleNoteLabel_) return;
  if (theme_.usingFallbackStyle()) {
    styleNoteLabel_->setText(
        QStringLiteral("%1 (fallback from %2 for palette contrast)")
            .arg(theme_.activeStyleName(), theme_.nativeStyleName()));
  } else {
    styleNoteLabel_->setText(
        QStringLiteral("%1 (native: %2)").arg(theme_.activeStyleName(), theme_.nativeStyleName()));
  }
}

}  // namespace iota::studio_qt
