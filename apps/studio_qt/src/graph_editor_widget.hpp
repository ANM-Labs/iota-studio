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
#include "iota/model/keyframes.hpp"
#include "iota/model/scene.hpp"

#include <QWidget>

#include <vector>

class QCheckBox;
class QComboBox;
class QPaintDevice;
class QToolButton;

namespace iota::studio_qt {

class GraphEditorCanvas;

/// Custom QPainter Value/Speed Bezier Graph Editor driven by EditorSurfaceTokens.
/// Operates directly on Project::desktopTracks using iota::model::getSegmentCubicBezier,
/// evaluateKeyframeTrackSpeed, and Keyframe tangent fields.
class GraphEditorWidget : public QWidget {
  Q_OBJECT

 public:
  enum class GraphMode : uint8_t {
    Value = 0,
    Speed = 1,
  };

  GraphEditorWidget(iota::model::Project* project,
                    iota::editor_core::ElementSelection* elemSelection,
                    iota::editor_core::KeyframeSelection* keySelection,
                    QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void setPlaybackState(double globalTimeSec, int targetFps);
  void setMode(GraphMode mode);
  [[nodiscard]] GraphMode mode() const noexcept { return mode_; }
  void fitView();
  void refreshFromProject();
  void applyEasingToSelection(iota::model::KeyframeEasing easing);
  void renderCanvasTo(QPaintDevice& target);

 Q_SIGNALS:
  void seekRequested(double globalSeconds);
  void selectionChanged();
  void graphMutated(bool liveOnly, const QString& undoLabel);
  void statusMessage(const QString& message);

 private:
  [[nodiscard]] std::vector<int> visibleTrackIndices() const;
  [[nodiscard]] double activeCompStartSec() const noexcept;
  [[nodiscard]] double activeCompDurationSec() const noexcept;

  iota::model::Project* project_ = nullptr;
  iota::editor_core::ElementSelection* elemSel_ = nullptr;
  iota::editor_core::KeyframeSelection* keySel_ = nullptr;
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();

  GraphMode mode_ = GraphMode::Value;
  bool autoFitY_ = true;
  bool showAllCompTracks_ = false;
  double globalTimeSec_ = 0.0;
  int targetFps_ = 60;
  double viewStartSec_ = 0.0;
  double viewDurationSec_ = 6.0;
  float yMin_ = 0.0f;
  float yMax_ = 1.0f;

  QComboBox* modeCombo_ = nullptr;
  QCheckBox* autoFitCheck_ = nullptr;
  QCheckBox* showAllCheck_ = nullptr;
  GraphEditorCanvas* canvas_ = nullptr;

  friend class GraphEditorCanvas;
};

}  // namespace iota::studio_qt
