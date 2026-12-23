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

#include "theme_manager.hpp"

#include "iota/editor_core/command_registry.hpp"

#include <QDialog>
#include <QString>

#include <string>
#include <unordered_map>
#include <vector>

class QCheckBox;
class QComboBox;
class QKeySequenceEdit;
class QLabel;
class QSpinBox;

namespace iota::studio_qt {

struct StudioPreferences {
  int defaultPreviewWidth = 1280;
  int defaultPreviewHeight = 720;
  int defaultTargetFps = 60;
  bool fxaaEnabled = true;
  bool lowVramExportMode = false;

  void load();
  void save() const;
};

class PreferencesDialog : public QDialog {
  Q_OBJECT

 public:
  PreferencesDialog(ThemeManager& theme,
                    StudioPreferences& prefs,
                    const iota::editor_core::CommandRegistry* registry = nullptr,
                    std::unordered_map<std::string, QString>* shortcutOverrides = nullptr,
                    QWidget* parent = nullptr);

  static void loadShortcutOverrides(std::unordered_map<std::string, QString>& outOverrides);
  static void saveShortcutOverrides(const std::unordered_map<std::string, QString>& overrides);

 private:
  void updateStyleNote();

  ThemeManager& theme_;
  StudioPreferences& prefs_;
  const iota::editor_core::CommandRegistry* registry_ = nullptr;
  std::unordered_map<std::string, QString>* shortcutOverrides_ = nullptr;
  std::vector<std::pair<std::string, QKeySequenceEdit*>> shortcutEdits_;
  QComboBox* schemeCombo_ = nullptr;
  QComboBox* styleCombo_ = nullptr;
  QLabel* styleNoteLabel_ = nullptr;
  QSpinBox* widthSpin_ = nullptr;
  QSpinBox* heightSpin_ = nullptr;
  QSpinBox* fpsSpin_ = nullptr;
  QCheckBox* fxaaCheck_ = nullptr;
  QCheckBox* lowVramCheck_ = nullptr;
};

}  // namespace iota::studio_qt
