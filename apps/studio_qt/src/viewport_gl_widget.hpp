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

#include <QOpenGLExtraFunctions>
#include <QOpenGLWidget>
#include <QString>

namespace iota::studio_qt {

class PreviewRenderHost;

/// Thin QOpenGLWidget presenter that only blits PreviewRenderHost's shared offscreen texture.
/// Owns ONLY one empty VAO and one tiny blit shader, so hiding, floating, re-docking,
/// resizing, or destroying this widget never affects SceneRenderer, shaders, or exports.
class ViewportGLWidget : public QOpenGLWidget, protected QOpenGLExtraFunctions {
  Q_OBJECT

 public:
  explicit ViewportGLWidget(QWidget* parent = nullptr);
  ~ViewportGLWidget() override;

  void setHost(PreviewRenderHost* host);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void setHudVisible(bool visible);
  void setHudOverlayText(const QString& text);

  [[nodiscard]] bool hudVisible() const noexcept { return hudVisible_; }

 protected:
  void initializeGL() override;
  void resizeGL(int w, int h) override;
  void paintGL() override;

 private:
  void initBlitResources();
  void cleanupGlResources();

  PreviewRenderHost* host_ = nullptr;
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  bool hudVisible_ = true;
  QString hudText_;

  GLuint blitVao_ = 0;
  GLuint blitProgram_ = 0;
  GLint texUniformLoc_ = -1;
  bool glReady_ = false;
  QMetaObject::Connection destroyConn_;
};

}  // namespace iota::studio_qt
