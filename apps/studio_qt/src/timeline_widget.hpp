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

#include "iota/audio/audio_engine.hpp"
#include "iota/editor_core/clipboard_service.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/model/scene.hpp"

#include <QString>
#include <QWidget>

#include <set>
#include <string>

class QCheckBox;
class QPaintDevice;
class QScrollBar;
class QTabBar;

namespace iota::studio_qt {

class TimelineCanvas;

/// Full custom QPainter Timeline panel driven exclusively by EditorSurfaceTokens.
/// Includes composition tabs, cached mip-pyramid waveform, work area handles, markers,
/// layer clip trim/slip bars, expanded keyframe sub-tracks, marquee multi-selection,
/// Alt-drag proportional stretch, easing shapes, and keyboard/context actions.
class TimelineWidget : public QWidget {
  Q_OBJECT

 public:
  TimelineWidget(iota::model::Project* project,
                 iota::audio::AudioEngine* audio,
                 iota::editor_core::ElementSelection* elemSelection,
                 iota::editor_core::KeyframeSelection* keySelection,
                 iota::editor_core::ClipboardService* clipboard,
                 QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void setPlaybackState(double globalTimeSec, int targetFps);
  void refreshFromProject();
  void zoomToFit();

  [[nodiscard]] bool hasTimelineFocus() const noexcept;
  [[nodiscard]] bool snapEnabled() const noexcept { return snapEnabled_; }
  void renderCanvasTo(QPaintDevice& target);

 Q_SIGNALS:
  void seekRequested(double globalSeconds);
  void activeCompositionChanged(int compIdx);
  void selectionChanged();
  void timelineMutated(bool liveOnly, const QString& undoLabel, bool resetSim);
  void requestCommand(const QString& commandId);
  void statusMessage(const QString& message);

 private:
  void rebuildCompTabs();
  void syncScrollBars();

  iota::model::Project* project_ = nullptr;
  iota::audio::AudioEngine* audio_ = nullptr;
  iota::editor_core::ElementSelection* elemSel_ = nullptr;
  iota::editor_core::KeyframeSelection* keySel_ = nullptr;
  iota::editor_core::ClipboardService* clipboard_ = nullptr;
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();

  double globalTimeSec_ = 0.0;
  int targetFps_ = 60;
  double viewStartSec_ = 0.0;
  double viewDurationSec_ = 12.0;
  int scrollY_ = 0;
  bool snapEnabled_ = true;
  bool updatingUi_ = false;
  std::set<std::pair<int, int>> expandedRows_;  // (compIdx, elemIdx), elemIdx==-1 for comp props

  QTabBar* compTabs_ = nullptr;
  QCheckBox* snapCheck_ = nullptr;
  QCheckBox* loopCheck_ = nullptr;
  QScrollBar* hScroll_ = nullptr;
  QScrollBar* vScroll_ = nullptr;
  TimelineCanvas* canvas_ = nullptr;

  friend class TimelineCanvas;
};

}  // namespace iota::studio_qt
