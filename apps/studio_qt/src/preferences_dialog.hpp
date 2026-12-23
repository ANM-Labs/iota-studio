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

#include <QDialog>

class QCheckBox;
class QComboBox;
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
  PreferencesDialog(ThemeManager& theme, StudioPreferences& prefs, QWidget* parent = nullptr);

 private:
  void updateStyleNote();

  ThemeManager& theme_;
  StudioPreferences& prefs_;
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
