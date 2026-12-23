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

#include "viewport_gl_widget.hpp"

#include "preview_render_host.hpp"

#include <QFontMetrics>
#include <QOpenGLContext>
#include <QPainter>
#include <QRectF>

#include <algorithm>
#include <cstring>

namespace iota::studio_qt {

namespace {

constexpr const char* kBlitVertSrc = R"(#version 330 core
out vec2 v_uv;
void main() {
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
  v_uv = pos * 0.5 + 0.5;
  gl_Position = vec4(pos, 0.0, 1.0);
}
)";

constexpr const char* kBlitFragSrc = R"(#version 330 core
in vec2 v_uv;
uniform sampler2D u_tex;
out vec4 fragColor;
void main() {
  fragColor = texture(u_tex, v_uv);
}
)";

GLuint compileStage(QOpenGLExtraFunctions* gl, GLenum type, const char* src) {
  GLuint sh = gl->glCreateShader(type);
  gl->glShaderSource(sh, 1, &src, nullptr);
  gl->glCompileShader(sh);
  GLint ok = 0;
  gl->glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    gl->glDeleteShader(sh);
    return 0;
  }
  return sh;
}

}  // namespace

ViewportGLWidget::ViewportGLWidget(QWidget* parent) : QOpenGLWidget(parent) {
  setUpdateBehavior(QOpenGLWidget::NoPartialUpdate);
  setMinimumSize(160, 90);
}

ViewportGLWidget::~ViewportGLWidget() {
  if (destroyConn_) {
    disconnect(destroyConn_);
    destroyConn_ = {};
  }
  if (context() && context()->isValid() && glReady_) {
    makeCurrent();
    cleanupGlResources();
    doneCurrent();
  }
}

void ViewportGLWidget::setHost(PreviewRenderHost* host) {
  host_ = host;
  update();
}

void ViewportGLWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  update();
}

void ViewportGLWidget::setHudVisible(bool visible) {
  if (hudVisible_ != visible) {
    hudVisible_ = visible;
    update();
  }
}

void ViewportGLWidget::setHudOverlayText(const QString& text) {
  if (hudText_ != text) {
    hudText_ = text;
    if (hudVisible_) {
      update();
    }
  }
}

void ViewportGLWidget::initBlitResources() {
  GLuint vs = compileStage(this, GL_VERTEX_SHADER, kBlitVertSrc);
  GLuint fs = compileStage(this, GL_FRAGMENT_SHADER, kBlitFragSrc);
  if (vs == 0 || fs == 0) {
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    return;
  }
  blitProgram_ = glCreateProgram();
  glAttachShader(blitProgram_, vs);
  glAttachShader(blitProgram_, fs);
  glLinkProgram(blitProgram_);
  glDeleteShader(vs);
  glDeleteShader(fs);

  GLint linked = 0;
  glGetProgramiv(blitProgram_, GL_LINK_STATUS, &linked);
  if (!linked) {
    glDeleteProgram(blitProgram_);
    blitProgram_ = 0;
    return;
  }
  texUniformLoc_ = glGetUniformLocation(blitProgram_, "u_tex");
  glGenVertexArrays(1, &blitVao_);
  glReady_ = (blitVao_ != 0 && blitProgram_ != 0);
}

void ViewportGLWidget::cleanupGlResources() {
  if (blitVao_ != 0) {
    glDeleteVertexArrays(1, &blitVao_);
    blitVao_ = 0;
  }
  if (blitProgram_ != 0) {
    glDeleteProgram(blitProgram_);
    blitProgram_ = 0;
  }
  texUniformLoc_ = -1;
  glReady_ = false;
}

void ViewportGLWidget::initializeGL() {
  initializeOpenGLFunctions();
  if (destroyConn_) {
    disconnect(destroyConn_);
  }
  destroyConn_ = connect(context(), &QOpenGLContext::aboutToBeDestroyed, this, [this]() {
    if (context() && context()->isValid()) {
      makeCurrent();
      cleanupGlResources();
      doneCurrent();
    }
  }, Qt::DirectConnection);
  initBlitResources();
}

void ViewportGLWidget::resizeGL(int /*w*/, int /*h*/) {
  // Viewport rect is computed in physical pixels inside paintGL().
}

void ViewportGLWidget::paintGL() {
  const qreal dpr = devicePixelRatioF();
  const int physW = std::max(1, static_cast<int>(std::lround(width() * dpr)));
  const int physH = std::max(1, static_cast<int>(std::lround(height() * dpr)));

  glViewport(0, 0, physW, physH);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);

  const QColor& bg = tokens_.canvasBg;
  glClearColor(bg.redF(), bg.greenF(), bg.blueF(), 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  if (glReady_ && host_ && host_->hasOutput()) {
    if (void* fence = host_->outputFence()) {
      glWaitSync(static_cast<GLsync>(fence), 0, GL_TIMEOUT_IGNORED);
    }

    const int srcW = std::max(1, host_->outputWidth());
    const int srcH = std::max(1, host_->outputHeight());
    const double srcAspect = static_cast<double>(srcW) / static_cast<double>(srcH);
    double drawW = static_cast<double>(physW);
    double drawH = drawW / srcAspect;
    if (drawH > static_cast<double>(physH)) {
      drawH = static_cast<double>(physH);
      drawW = drawH * srcAspect;
    }
    const int vpX = static_cast<int>(std::lround((physW - drawW) * 0.5));
    const int vpY = static_cast<int>(std::lround((physH - drawH) * 0.5));
    const int vpW = std::max(1, static_cast<int>(std::lround(drawW)));
    const int vpH = std::max(1, static_cast<int>(std::lround(drawH)));

    glViewport(vpX, vpY, vpW, vpH);
    glUseProgram(blitProgram_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, host_->outputTextureId());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (texUniformLoc_ >= 0) {
      glUniform1i(texUniformLoc_, 0);
    }
    glBindVertexArray(blitVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Restore clean GL state before QPainter overlay.
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glViewport(0, 0, physW, physH);
  }

  if (hudVisible_ && !hudText_.isEmpty()) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    QFont font = p.font();
    font.setPointSizeF(std::max(8.0, font.pointSizeF() - 1.0));
    font.setStyleHint(QFont::Monospace);
    p.setFont(font);
    const QFontMetrics fm(font);
    const QRect textRect = fm.boundingRect(hudText_);
    const int padX = 8;
    const int padY = 4;
    const QRectF pill(10.0, 10.0, textRect.width() + padX * 2, textRect.height() + padY * 2);

    QColor pillBg = tokens_.panelBg;
    pillBg.setAlpha(tokens_.isDark ? 195 : 215);
    p.setPen(QPen(tokens_.borderStrong, 1.0));
    p.setBrush(pillBg);
    p.drawRoundedRect(pill, tokens_.radiusSm, tokens_.radiusSm);

    p.setPen(tokens_.textPrimary);
    p.drawText(pill, Qt::AlignCenter, hudText_);
    p.end();
  }
}

}  // namespace iota::studio_qt
