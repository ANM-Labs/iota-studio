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
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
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

void PreferencesDialog::loadShortcutOverrides(std::unordered_map<std::string, QString>& outOverrides) {
  outOverrides.clear();
  QSettings s(kSettingsOrg, kSettingsApp);
  s.beginGroup(QStringLiteral("shortcuts"));
  for (const QString& key : s.childKeys()) {
    outOverrides[key.toStdString()] = s.value(key).toString();
  }
  s.endGroup();
}

void PreferencesDialog::saveShortcutOverrides(const std::unordered_map<std::string, QString>& overrides) {
  QSettings s(kSettingsOrg, kSettingsApp);
  s.remove(QStringLiteral("shortcuts"));
  s.beginGroup(QStringLiteral("shortcuts"));
  for (const auto& [cmdId, seq] : overrides) {
    s.setValue(QString::fromStdString(cmdId), seq);
  }
  s.endGroup();
}

PreferencesDialog::PreferencesDialog(ThemeManager& theme,
                                     StudioPreferences& prefs,
                                     const iota::editor_core::CommandRegistry* registry,
                                     std::unordered_map<std::string, QString>* shortcutOverrides,
                                     QWidget* parent)
    : QDialog(parent),
      theme_(theme),
      prefs_(prefs),
      registry_(registry),
      shortcutOverrides_(shortcutOverrides) {
  setWindowTitle(QStringLiteral("Preferences"));
  resize(540, 420);

  auto* root = new QVBoxLayout(this);
  auto* tabs = new QTabWidget(this);

  auto* genPage = new QWidget(tabs);
  auto* genLayout = new QVBoxLayout(genPage);

  auto* appBox = new QGroupBox(QStringLiteral("Appearance"), genPage);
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
  genLayout->addWidget(appBox);

  auto* prevBox = new QGroupBox(QStringLiteral("Preview && Export Defaults"), genPage);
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
  genLayout->addWidget(prevBox);
  genLayout->addStretch();
  tabs->addTab(genPage, QStringLiteral("General"));

  if (registry_ && shortcutOverrides_) {
    auto* scPage = new QWidget(tabs);
    auto* scLayout = new QVBoxLayout(scPage);
    auto* table = new QTableWidget(scPage);
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({QStringLiteral("Category"), QStringLiteral("Command"), QStringLiteral("Shortcut")});
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table->verticalHeader()->setVisible(false);

    const auto& cmds = registry_->all();
    table->setRowCount(static_cast<int>(cmds.size()));
    shortcutEdits_.clear();
    shortcutEdits_.reserve(cmds.size());
    for (int i = 0; i < static_cast<int>(cmds.size()); ++i) {
      const auto& cmd = cmds[static_cast<size_t>(i)];
      auto* catItem = new QTableWidgetItem(QString::fromStdString(cmd.category));
      catItem->setFlags(catItem->flags() & ~Qt::ItemIsEditable);
      auto* lblItem = new QTableWidgetItem(QString::fromStdString(cmd.label));
      lblItem->setFlags(lblItem->flags() & ~Qt::ItemIsEditable);
      table->setItem(i, 0, catItem);
      table->setItem(i, 1, lblItem);

      auto* edit = new QKeySequenceEdit(table);
      QString active = QString::fromStdString(cmd.defaultShortcut);
      if (const auto it = shortcutOverrides_->find(cmd.id); it != shortcutOverrides_->end()) {
        active = it->second;
      }
      edit->setKeySequence(QKeySequence(active));
      table->setCellWidget(i, 2, edit);
      shortcutEdits_.emplace_back(cmd.id, edit);
    }
    scLayout->addWidget(table, 1);

    auto* resetBtn = new QPushButton(QStringLiteral("Reset Shortcuts to Defaults"), scPage);
    connect(resetBtn, &QPushButton::clicked, this, [this]() {
      if (!registry_) return;
      for (const auto& [cmdId, edit] : shortcutEdits_) {
        if (const auto* cmd = registry_->find(cmdId)) {
          edit->setKeySequence(QKeySequence(QString::fromStdString(cmd->defaultShortcut)));
        }
      }
    });
    scLayout->addWidget(resetBtn, 0, Qt::AlignRight);
    tabs->addTab(scPage, QStringLiteral("Shortcuts"));
  }

  root->addWidget(tabs, 1);

  auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  connect(btns, &QDialogButtonBox::accepted, this, [this]() {
    prefs_.defaultPreviewWidth = widthSpin_->value();
    prefs_.defaultPreviewHeight = heightSpin_->value();
    prefs_.defaultTargetFps = fpsSpin_->value();
    prefs_.fxaaEnabled = fxaaCheck_->isChecked();
    prefs_.lowVramExportMode = lowVramCheck_->isChecked();
    prefs_.save();
    if (registry_ && shortcutOverrides_) {
      shortcutOverrides_->clear();
      for (const auto& [cmdId, edit] : shortcutEdits_) {
        const auto* cmd = registry_->find(cmdId);
        const QString defSeq = cmd ? QString::fromStdString(cmd->defaultShortcut) : QString{};
        const QString curSeq = edit->keySequence().toString(QKeySequence::PortableText);
        if (curSeq != defSeq) {
          (*shortcutOverrides_)[cmdId] = curSeq;
        }
      }
      saveShortcutOverrides(*shortcutOverrides_);
    }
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
