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

#include "theme_tokens.hpp"

#include "iota/editor_core/selection_model.hpp"
#include "iota/engine/scene_renderer.hpp"
#include "iota/model/scene.hpp"

#include <QString>
#include <QWidget>

#include <array>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;

namespace iota::studio_qt {

class ScrubSpinBox;
class SoundKeysCanvas;
class SoundKeysMeterBar;

/// Dockable custom QPainter SoundKeys panel styled exclusively from EditorSurfaceTokens.
/// Displays the live FFT spectrum, interactive R1/R2/R3 drag boxes, per-range meters,
/// and quick range mode / falloff controls without rebuilding widgets during playback.
class SoundKeysWidget : public QWidget {
  Q_OBJECT

 public:
  SoundKeysWidget(iota::model::Project* project,
                  iota::editor_core::ElementSelection* selection,
                  QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void refreshFromProject();
  void updateLiveStats(const iota::engine::RenderFrameStats& stats);

  [[nodiscard]] int activeRangeIndex() const noexcept { return activeRangeIdx_; }
  void setActiveRangeIndex(int idx);

 Q_SIGNALS:
  void soundKeysModified(bool liveOnly, const QString& undoLabel);
  void requestAddSoundKeysLayer();

 private:
  [[nodiscard]] iota::model::Element* findTargetSoundKeysElement() const;
  void syncControlsFromElement();
  void updateRangeButtonsStyle();

  iota::model::Project* project_ = nullptr;
  iota::editor_core::ElementSelection* selection_ = nullptr;
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  iota::engine::RenderFrameStats lastStats_;
  int activeRangeIdx_ = 0;
  bool updatingUi_ = false;

  QWidget* emptyStateWidget_ = nullptr;
  QWidget* activeHost_ = nullptr;
  QLabel* targetNameLabel_ = nullptr;
  std::array<QPushButton*, 3> rangeBtns_{};
  QPushButton* fullBtn_ = nullptr;
  SoundKeysCanvas* canvas_ = nullptr;

  std::array<QCheckBox*, 3> meterChecks_{};
  std::array<QPushButton*, 3> meterBtns_{};
  std::array<SoundKeysMeterBar*, 3> meterBars_{};
  std::array<QLabel*, 3> meterLabels_{};

  QComboBox* modeCombo_ = nullptr;
  QComboBox* falloffCombo_ = nullptr;
  ScrubSpinBox* falloffSecSpin_ = nullptr;
};

}  // namespace iota::studio_qt
