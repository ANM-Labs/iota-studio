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

#include "iota/model/scene.hpp"

#include <QString>
#include <QWidget>

#include <string>

class QComboBox;
class QLabel;
class QPushButton;

namespace iota::studio_qt {

class CodeEditorWidget;

/// Edits embedded GLSL shaders in Project::localAssets ("local:<name>").
class ShaderEditorWidget : public QWidget {
  Q_OBJECT

 public:
  explicit ShaderEditorWidget(iota::model::Project* project, QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void refreshShaderList();
  bool createShaderAsset(const QString& filename, const QString& initialSource = {});
  bool applyCurrentShader();
  [[nodiscard]] QString currentShaderName() const;
  [[nodiscard]] CodeEditorWidget* editor() const noexcept { return editor_; }

 Q_SIGNALS:
  void shaderSaved(const QString& assetName);
  void statusMessage(const QString& message);

 private:
  void loadSelectedShader();
  void updateDirtyLabel();

  iota::model::Project* project_ = nullptr;
  QComboBox* shaderCombo_ = nullptr;
  QPushButton* newBtn_ = nullptr;
  QPushButton* applyBtn_ = nullptr;
  QLabel* statusLabel_ = nullptr;
  CodeEditorWidget* editor_ = nullptr;
  std::string currentName_;
  bool loading_ = false;
  bool dirty_ = false;
};

}  // namespace iota::studio_qt
