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
#include "iota/editor_core/selection_model.hpp"
#include "iota/model/scene.hpp"
#include "iota/script/lua_engine.hpp"

#include <QString>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;

namespace iota::studio_qt {

class CodeEditorWidget;

/// Two-mode Lua 5.4 script editor:
/// 1) Automation: runs sandboxed scripts via iota::script::runScript() against the live project.
/// 2) Live Shader Hook: edits ProjectMetadata::liveScriptEnabled / liveScriptCode (on_frame(ctx)).
class ScriptEditorWidget : public QWidget {
  Q_OBJECT

 public:
  ScriptEditorWidget(iota::model::Project* project,
                     iota::audio::AudioEngine* audio,
                     iota::editor_core::ElementSelection* selection,
                     QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void refreshFromProject();
  iota::script::ScriptRunResult runAutomationScript();
  [[nodiscard]] CodeEditorWidget* automationEditor() const noexcept { return autoEditor_; }
  [[nodiscard]] CodeEditorWidget* liveEditor() const noexcept { return liveEditor_; }

 Q_SIGNALS:
  void projectMutated(const QString& undoLabel);
  void liveScriptChanged();
  void statusMessage(const QString& message);

 private:
  void loadStarterScript(int index);
  void appendLogs(const iota::script::ScriptRunResult& res);

  iota::model::Project* project_ = nullptr;
  iota::audio::AudioEngine* audio_ = nullptr;
  iota::editor_core::ElementSelection* sel_ = nullptr;

  QTabWidget* tabs_ = nullptr;
  QComboBox* starterCombo_ = nullptr;
  QPushButton* runBtn_ = nullptr;
  CodeEditorWidget* autoEditor_ = nullptr;
  QPlainTextEdit* console_ = nullptr;

  QCheckBox* liveEnableCheck_ = nullptr;
  CodeEditorWidget* liveEditor_ = nullptr;
  bool loadingLive_ = false;
};

}  // namespace iota::studio_qt
