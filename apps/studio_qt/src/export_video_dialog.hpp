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

#include "iota/export/video_exporter.hpp"
#include "iota/model/scene.hpp"

#include <QDialog>
#include <QTimer>

#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace iota::studio_qt {

class ExportVideoDialog : public QDialog {
  Q_OBJECT

 public:
  ExportVideoDialog(const iota::model::Project& project,
                    double audioDurationSec,
                    int defaultWidth,
                    int defaultHeight,
                    int defaultFps,
                    bool defaultFxaa,
                    QWidget* parent = nullptr);

  [[nodiscard]] iota::export_video::ExportSettings settings() const { return resultSettings_; }
  [[nodiscard]] std::optional<iota::export_video::HardwareEncoderCapabilities> probedCapabilities() const {
    return probedCaps_;
  }

 private:
  void pollEncoderProbe();
  void onAccept();

  iota::export_video::HardwareEncoderProbe probe_;
  std::optional<iota::export_video::HardwareEncoderCapabilities> probedCaps_;
  QTimer probeTimer_;

  QLineEdit* pathEdit_ = nullptr;
  QComboBox* compCombo_ = nullptr;
  QComboBox* resPresetCombo_ = nullptr;
  QSpinBox* widthSpin_ = nullptr;
  QSpinBox* heightSpin_ = nullptr;
  QSpinBox* fpsSpin_ = nullptr;
  QSpinBox* bitrateSpin_ = nullptr;
  QComboBox* codecCombo_ = nullptr;
  QComboBox* backendCombo_ = nullptr;
  QComboBox* presetCombo_ = nullptr;
  QCheckBox* fallbackCheck_ = nullptr;
  QLineEdit* startEdit_ = nullptr;
  QLineEdit* endEdit_ = nullptr;
  QSpinBox* preRollSpin_ = nullptr;
  QCheckBox* fxaaCheck_ = nullptr;
  QCheckBox* align16Check_ = nullptr;
  QLabel* capsLabel_ = nullptr;

  iota::export_video::ExportSettings resultSettings_;
};

}  // namespace iota::studio_qt
