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

#include "export_video_dialog.hpp"

#include "iota/core/utf8_path.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace iota::studio_qt {

ExportVideoDialog::ExportVideoDialog(const iota::model::Project& project,
                                     double audioDurationSec,
                                     int defaultWidth,
                                     int defaultHeight,
                                     int defaultFps,
                                     bool defaultFxaa,
                                     QWidget* parent)
    : QDialog(parent) {
  setWindowTitle(QStringLiteral("Export Video"));
  resize(520, 520);

  auto* root = new QVBoxLayout(this);
  auto* form = new QFormLayout();

  auto* pathRow = new QHBoxLayout();
  pathEdit_ = new QLineEdit(QStringLiteral("output.mp4"), this);
  auto* browseBtn = new QPushButton(QStringLiteral("Browse..."), this);
  connect(browseBtn, &QPushButton::clicked, this, [this]() {
    const QString chosen = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export Video To"), pathEdit_->text(),
        QStringLiteral("MP4 Video (*.mp4);;MKV Video (*.mkv);;All Files (*)"));
    if (!chosen.isEmpty()) pathEdit_->setText(chosen);
  });
  pathRow->addWidget(pathEdit_, 1);
  pathRow->addWidget(browseBtn);
  form->addRow(QStringLiteral("Output Path"), pathRow);

  compCombo_ = new QComboBox(this);
  compCombo_->addItem(QStringLiteral("(Main Composition)"), QString());
  for (const auto& c : project.compositions) {
    compCombo_->addItem(QString::fromStdString(c.displayName), QString::fromStdString(c.id));
  }
  form->addRow(QStringLiteral("Composition"), compCombo_);

  resPresetCombo_ = new QComboBox(this);
  resPresetCombo_->addItem(QStringLiteral("Custom"));
  resPresetCombo_->addItem(QStringLiteral("1280×720 (720p)"));
  resPresetCombo_->addItem(QStringLiteral("1920×1080 (1080p)"));
  resPresetCombo_->addItem(QStringLiteral("2560×1440 (1440p)"));
  resPresetCombo_->addItem(QStringLiteral("3840×2160 (4K)"));
  connect(resPresetCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
    switch (idx) {
      case 1: widthSpin_->setValue(1280); heightSpin_->setValue(720); break;
      case 2: widthSpin_->setValue(1920); heightSpin_->setValue(1080); break;
      case 3: widthSpin_->setValue(2560); heightSpin_->setValue(1440); break;
      case 4: widthSpin_->setValue(3840); heightSpin_->setValue(2160); break;
      default: break;
    }
  });
  form->addRow(QStringLiteral("Preset"), resPresetCombo_);

  auto* dimRow = new QHBoxLayout();
  widthSpin_ = new QSpinBox(this);
  widthSpin_->setRange(64, 7680);
  widthSpin_->setValue(std::clamp(defaultWidth, 64, 7680));
  heightSpin_ = new QSpinBox(this);
  heightSpin_->setRange(64, 4320);
  heightSpin_->setValue(std::clamp(defaultHeight, 64, 4320));
  fpsSpin_ = new QSpinBox(this);
  fpsSpin_->setRange(15, 120);
  fpsSpin_->setValue(std::clamp(defaultFps, 15, 120));
  dimRow->addWidget(widthSpin_);
  dimRow->addWidget(new QLabel(QStringLiteral("×"), this));
  dimRow->addWidget(heightSpin_);
  dimRow->addWidget(new QLabel(QStringLiteral("@"), this));
  dimRow->addWidget(fpsSpin_);
  dimRow->addWidget(new QLabel(QStringLiteral("fps"), this));
  form->addRow(QStringLiteral("Dimensions"), dimRow);

  bitrateSpin_ = new QSpinBox(this);
  bitrateSpin_->setRange(500, 200000);
  bitrateSpin_->setSingleStep(1000);
  bitrateSpin_->setValue(12000);
  bitrateSpin_->setSuffix(QStringLiteral(" kbps"));
  form->addRow(QStringLiteral("Bitrate"), bitrateSpin_);

  codecCombo_ = new QComboBox(this);
  codecCombo_->addItem(QStringLiteral("H.264 (AVC)"), static_cast<int>(iota::export_video::VideoCodec::H264));
  codecCombo_->addItem(QStringLiteral("H.265 (HEVC)"), static_cast<int>(iota::export_video::VideoCodec::H265));
  codecCombo_->addItem(QStringLiteral("AV1"), static_cast<int>(iota::export_video::VideoCodec::AV1));
  form->addRow(QStringLiteral("Codec"), codecCombo_);

  backendCombo_ = new QComboBox(this);
  backendCombo_->addItem(QStringLiteral("Auto (Best Hardware/CPU)"), static_cast<int>(iota::export_video::VideoEncoderBackend::Auto));
  backendCombo_->addItem(QStringLiteral("CPU Software"), static_cast<int>(iota::export_video::VideoEncoderBackend::CpuSoftware));
  backendCombo_->addItem(QStringLiteral("NVIDIA NVENC"), static_cast<int>(iota::export_video::VideoEncoderBackend::NvidiaNvenc));
  backendCombo_->addItem(QStringLiteral("AMD AMF"), static_cast<int>(iota::export_video::VideoEncoderBackend::AmdAmf));
  backendCombo_->addItem(QStringLiteral("Intel QSV"), static_cast<int>(iota::export_video::VideoEncoderBackend::IntelQsv));
  backendCombo_->addItem(QStringLiteral("Linux VA-API"), static_cast<int>(iota::export_video::VideoEncoderBackend::LinuxVaApi));
  form->addRow(QStringLiteral("Encoder"), backendCombo_);

  presetCombo_ = new QComboBox(this);
  presetCombo_->addItem(QStringLiteral("Fast"), static_cast<int>(iota::export_video::EncoderPreset::Fast));
  presetCombo_->addItem(QStringLiteral("Balanced"), static_cast<int>(iota::export_video::EncoderPreset::Balanced));
  presetCombo_->addItem(QStringLiteral("Quality"), static_cast<int>(iota::export_video::EncoderPreset::Quality));
  presetCombo_->setCurrentIndex(1);
  form->addRow(QStringLiteral("Quality Preset"), presetCombo_);

  fallbackCheck_ = new QCheckBox(QStringLiteral("Fallback to CPU encoder if hardware init fails"), this);
  fallbackCheck_->setChecked(true);
  form->addRow(QString(), fallbackCheck_);

  auto* rangeRow = new QHBoxLayout();
  startEdit_ = new QLineEdit(QString::fromStdString(iota::export_video::formatExportTimecode(0.0)), this);
  endEdit_ = new QLineEdit(QString::fromStdString(
                               iota::export_video::formatExportTimecode(std::max(1.0, audioDurationSec))),
                           this);
  rangeRow->addWidget(startEdit_);
  rangeRow->addWidget(new QLabel(QStringLiteral("to"), this));
  rangeRow->addWidget(endEdit_);
  form->addRow(QStringLiteral("Range"), rangeRow);

  preRollSpin_ = new QSpinBox(this);
  preRollSpin_->setRange(0, 600);
  preRollSpin_->setValue(60);
  form->addRow(QStringLiteral("Pre-roll Frames"), preRollSpin_);

  fxaaCheck_ = new QCheckBox(QStringLiteral("Enable FXAA"), this);
  fxaaCheck_->setChecked(defaultFxaa);
  form->addRow(QString(), fxaaCheck_);

  align16Check_ = new QCheckBox(QStringLiteral("Force 16-pixel dimension alignment"), this);
  align16Check_->setChecked(false);
  form->addRow(QString(), align16Check_);

  capsLabel_ = new QLabel(QStringLiteral("Probing FFmpeg hardware encoders..."), this);
  capsLabel_->setWordWrap(true);
  form->addRow(QStringLiteral("Capabilities"), capsLabel_);

  root->addLayout(form);

  auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  btns->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Start Export"));
  connect(btns, &QDialogButtonBox::accepted, this, &ExportVideoDialog::onAccept);
  connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
  root->addWidget(btns);

  probe_.startAsync();
  probeTimer_.setInterval(200);
  connect(&probeTimer_, &QTimer::timeout, this, &ExportVideoDialog::pollEncoderProbe);
  probeTimer_.start();
}

void ExportVideoDialog::pollEncoderProbe() {
  if (!probe_.isProbing()) {
    probeTimer_.stop();
    const auto caps = probe_.snapshot();
    probedCaps_ = caps;
    if (capsLabel_) {
      capsLabel_->setText(QString::fromStdString(caps.summaryText()));
    }
  }
}

void ExportVideoDialog::onAccept() {
  const QString p = pathEdit_->text().trimmed();
  if (p.isEmpty()) {
    QMessageBox::warning(this, QStringLiteral("Invalid Output"), QStringLiteral("Please choose an output file path."));
    return;
  }

  resultSettings_.outputPath = iota::core::pathFromUtf8(p.toStdString());
  resultSettings_.width = widthSpin_->value();
  resultSettings_.height = heightSpin_->value();
  resultSettings_.fps = fpsSpin_->value();
  resultSettings_.videoBitrateKbps = bitrateSpin_->value();
  resultSettings_.codec = static_cast<iota::export_video::VideoCodec>(codecCombo_->currentData().toInt());
  resultSettings_.encoderBackend =
      static_cast<iota::export_video::VideoEncoderBackend>(backendCombo_->currentData().toInt());
  resultSettings_.encoderPreset = static_cast<iota::export_video::EncoderPreset>(presetCombo_->currentData().toInt());
  resultSettings_.fallbackToCpuOnError = fallbackCheck_->isChecked();
  resultSettings_.preRollFrames = preRollSpin_->value();
  resultSettings_.fxaa = fxaaCheck_->isChecked();
  resultSettings_.align16 = align16Check_->isChecked();
  resultSettings_.targetCompositionId = compCombo_->currentData().toString().toStdString();

  if (auto s = iota::export_video::parseExportTimecode(startEdit_->text().toStdString())) {
    resultSettings_.startSec = std::max(0.0, *s);
  }
  if (auto e = iota::export_video::parseExportTimecode(endEdit_->text().toStdString())) {
    resultSettings_.endSec = std::max(0.0, *e);
  }
  accept();
}

}  // namespace iota::studio_qt
