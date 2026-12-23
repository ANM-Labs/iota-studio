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

#include "shader_editor_widget.hpp"
#include "code_editor_widget.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>
#include <QVBoxLayout>

#include <cctype>
#include <string_view>
#include <vector>

namespace iota::studio_qt {

namespace {

bool hasSuffixCI(std::string_view text, std::string_view suffix) noexcept {
  if (text.size() < suffix.size()) return false;
  const size_t off = text.size() - suffix.size();
  for (size_t i = 0; i < suffix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(text[off + i])) !=
        std::tolower(static_cast<unsigned char>(suffix[i]))) {
      return false;
    }
  }
  return true;
}

bool isShaderAssetName(std::string_view name) noexcept {
  return hasSuffixCI(name, ".glsl") || hasSuffixCI(name, ".frag") ||
         hasSuffixCI(name, ".vert") || hasSuffixCI(name, ".fsh") ||
         hasSuffixCI(name, ".vsh") || hasSuffixCI(name, ".fs") ||
         hasSuffixCI(name, ".vs");
}

constexpr const char* kDefaultShaderTemplate =
    "uniform sampler2D u_texture;\n"
    "uniform vec2 u_resolution;\n"
    "uniform float u_time;\n"
    "uniform float u_beat;\n"
    "uniform vec4 u_soundKeys;\n"
    "\n"
    "in vec2 v_uv;\n"
    "in vec4 v_color;\n"
    "out vec4 iota_FragColor;\n"
    "\n"
    "void main() {\n"
    "  vec4 src = texture(u_texture, v_uv);\n"
    "  float pulse = 0.85 + 0.15 * sin(u_time * 2.0 + v_uv.x * 6.28318);\n"
    "  iota_FragColor = vec4(src.rgb * pulse, src.a) * v_color;\n"
    "}\n";

}  // namespace

ShaderEditorWidget::ShaderEditorWidget(iota::model::Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(6);

  auto* bar = new QHBoxLayout();
  shaderCombo_ = new QComboBox(this);
  shaderCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  connect(shaderCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
    if (!loading_) loadSelectedShader();
  });
  bar->addWidget(shaderCombo_, 1);

  newBtn_ = new QPushButton(QStringLiteral("+ New"), this);
  connect(newBtn_, &QPushButton::clicked, this, [this]() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("New Shader Asset"),
                                         QStringLiteral("Filename (e.g. custom_fx.glsl):"),
                                         QLineEdit::Normal, QStringLiteral("custom_fx.glsl"), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    name = name.trimmed();
    if (!isShaderAssetName(name.toStdString())) name += QStringLiteral(".glsl");
    createShaderAsset(name);
  });
  bar->addWidget(newBtn_);

  applyBtn_ = new QPushButton(QStringLiteral("Apply"), this);
  connect(applyBtn_, &QPushButton::clicked, this, [this]() { applyCurrentShader(); });
  bar->addWidget(applyBtn_);
  root->addLayout(bar);

  editor_ = new CodeEditorWidget(CodeLanguage::Glsl, this);
  editor_->setPlaceholderText(QStringLiteral("Click \"+ New\" to create an embedded GLSL shader asset."));
  connect(editor_, &QPlainTextEdit::textChanged, this, [this]() {
    if (!loading_ && !currentName_.empty()) {
      dirty_ = true;
      updateDirtyLabel();
    }
  });
  root->addWidget(editor_, 1);

  statusLabel_ = new QLabel(QStringLiteral("No shader selected"), this);
  statusLabel_->setStyleSheet(QStringLiteral("font-size: 11px;"));
  root->addWidget(statusLabel_);

  auto* applyShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Return")), this);
  applyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
  connect(applyShortcut, &QShortcut::activated, this, [this]() { applyCurrentShader(); });

  refreshShaderList();
}

void ShaderEditorWidget::setProject(iota::model::Project* project) {
  project_ = project;
  currentName_.clear();
  refreshShaderList();
}

void ShaderEditorWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  if (editor_) editor_->setSurfaceTokens(tokens);
}

void ShaderEditorWidget::refreshShaderList() {
  loading_ = true;
  const std::string prev = currentName_;
  shaderCombo_->clear();
  int restoreIdx = -1;
  if (project_) {
    int idx = 0;
    for (const auto& [name, bytes] : project_->localAssets) {
      if (!isShaderAssetName(name)) continue;
      shaderCombo_->addItem(QString::fromStdString(name));
      if (name == prev) restoreIdx = idx;
      ++idx;
    }
  }
  const bool hasAny = shaderCombo_->count() > 0;
  editor_->setEnabled(hasAny);
  applyBtn_->setEnabled(hasAny);
  if (hasAny) {
    shaderCombo_->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
  } else {
    currentName_.clear();
    editor_->clear();
    dirty_ = false;
    statusLabel_->setText(QStringLiteral("No embedded shaders in project. Click \"+ New\" to add one."));
  }
  loading_ = false;
  if (hasAny) loadSelectedShader();
}

bool ShaderEditorWidget::createShaderAsset(const QString& filename, const QString& initialSource) {
  if (!project_ || filename.trimmed().isEmpty()) return false;
  const std::string name = filename.trimmed().toStdString();
  const std::string src = initialSource.isEmpty() ? std::string(kDefaultShaderTemplate)
                                                  : initialSource.toStdString();
  project_->localAssets[name] = iota::model::SharedBytes(
      std::vector<uint8_t>(src.begin(), src.end()));
  currentName_ = name;
  refreshShaderList();
  Q_EMIT shaderSaved(QString::fromStdString(name));
  Q_EMIT statusMessage(QStringLiteral("Created shader local:%1").arg(QString::fromStdString(name)));
  return true;
}

bool ShaderEditorWidget::applyCurrentShader() {
  if (!project_ || currentName_.empty() || !editor_) return false;
  const std::string utf8 = editor_->toPlainText().toStdString();
  project_->localAssets[currentName_] = iota::model::SharedBytes(
      std::vector<uint8_t>(utf8.begin(), utf8.end()));
  dirty_ = false;
  updateDirtyLabel();
  Q_EMIT shaderSaved(QString::fromStdString(currentName_));
  Q_EMIT statusMessage(QStringLiteral("Applied shader local:%1 (%2 bytes)")
                           .arg(QString::fromStdString(currentName_))
                           .arg(utf8.size()));
  return true;
}

QString ShaderEditorWidget::currentShaderName() const {
  return QString::fromStdString(currentName_);
}

void ShaderEditorWidget::loadSelectedShader() {
  if (!project_ || !shaderCombo_ || shaderCombo_->currentIndex() < 0) return;
  const std::string name = shaderCombo_->currentText().toStdString();
  const auto it = project_->localAssets.find(name);
  if (it == project_->localAssets.end()) return;
  loading_ = true;
  currentName_ = name;
  std::string src(reinterpret_cast<const char*>(it->second.data()), it->second.size());
  if (src.size() >= 3 &&
      static_cast<uint8_t>(src[0]) == 0xEF &&
      static_cast<uint8_t>(src[1]) == 0xBB &&
      static_cast<uint8_t>(src[2]) == 0xBF) {
    src.erase(0, 3);
  }
  editor_->setPlainText(QString::fromStdString(src));
  editor_->setErrorLine(0);
  dirty_ = false;
  loading_ = false;
  updateDirtyLabel();
}

void ShaderEditorWidget::updateDirtyLabel() {
  if (currentName_.empty()) {
    statusLabel_->setText(QStringLiteral("No shader selected"));
    return;
  }
  statusLabel_->setText(QStringLiteral("local:%1%2  ·  Ctrl+Enter to apply")
                            .arg(QString::fromStdString(currentName_))
                            .arg(dirty_ ? QStringLiteral(" *") : QString{}));
}

}  // namespace iota::studio_qt
