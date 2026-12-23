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

#include "script_editor_widget.hpp"
#include "code_editor_widget.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QTabWidget>
#include <QVBoxLayout>

#include <cctype>
#include <string_view>

namespace iota::studio_qt {

namespace {

int parseLuaErrorLine(std::string_view err) noexcept {
  const size_t colon1 = err.find(':');
  if (colon1 == std::string_view::npos) return 0;
  size_t i = colon1 + 1;
  int line = 0;
  while (i < err.size() && std::isdigit(static_cast<unsigned char>(err[i]))) {
    line = line * 10 + (err[i] - '0');
    ++i;
  }
  return (line > 0 && i < err.size() && err[i] == ':') ? line : 0;
}

}  // namespace

ScriptEditorWidget::ScriptEditorWidget(iota::model::Project* project,
                                       iota::audio::AudioEngine* audio,
                                       iota::editor_core::ElementSelection* selection,
                                       QWidget* parent)
    : QWidget(parent), project_(project), audio_(audio), sel_(selection) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(4, 4, 4, 4);
  root->setSpacing(4);

  tabs_ = new QTabWidget(this);

  // Tab 1: Automation
  auto* autoPage = new QWidget(tabs_);
  auto* autoLayout = new QVBoxLayout(autoPage);
  autoLayout->setContentsMargins(4, 4, 4, 4);
  autoLayout->setSpacing(4);

  auto* bar = new QHBoxLayout();
  starterCombo_ = new QComboBox(autoPage);
  starterCombo_->addItem(QStringLiteral("Starter Scripts..."));
  for (const auto& st : iota::script::bundledStarterScripts()) {
    starterCombo_->addItem(QString::fromStdString(st.title));
  }
  connect(starterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
    if (idx > 0) {
      loadStarterScript(idx - 1);
      starterCombo_->setCurrentIndex(0);
    }
  });
  bar->addWidget(starterCombo_, 1);

  runBtn_ = new QPushButton(QStringLiteral("Run (Ctrl+Enter)"), autoPage);
  connect(runBtn_, &QPushButton::clicked, this, [this]() { runAutomationScript(); });
  bar->addWidget(runBtn_);

  auto* clearBtn = new QPushButton(QStringLiteral("Clear Log"), autoPage);
  connect(clearBtn, &QPushButton::clicked, this, [this]() {
    if (console_) console_->clear();
  });
  bar->addWidget(clearBtn);
  autoLayout->addLayout(bar);

  auto* split = new QSplitter(Qt::Vertical, autoPage);
  autoEditor_ = new CodeEditorWidget(CodeLanguage::Lua, split);
  autoEditor_->setPlainText(QStringLiteral(
      "-- Iota Studio Lua 5.4 Automation\n"
      "log('Project:', project.name())\n"
      "if audio.duration() > 0 then\n"
      "  log('Audio duration:', string.format('%.2fs', audio.duration()))\n"
      "end\n"));
  split->addWidget(autoEditor_);

  console_ = new QPlainTextEdit(split);
  console_->setReadOnly(true);
  console_->setPlaceholderText(QStringLiteral("Script console output..."));
  split->addWidget(console_);
  split->setStretchFactor(0, 3);
  split->setStretchFactor(1, 1);
  autoLayout->addWidget(split, 1);

  tabs_->addTab(autoPage, QStringLiteral("Automation"));

  // Tab 2: Live Shader Hook
  auto* livePage = new QWidget(tabs_);
  auto* liveLayout = new QVBoxLayout(livePage);
  liveLayout->setContentsMargins(4, 4, 4, 4);
  liveLayout->setSpacing(4);

  auto* liveBar = new QHBoxLayout();
  liveEnableCheck_ = new QCheckBox(QStringLiteral("Enable per-frame on_frame(ctx) hook"), livePage);
  connect(liveEnableCheck_, &QCheckBox::toggled, this, [this](bool on) {
    if (loadingLive_ || !project_) return;
    project_->metadata.liveScriptEnabled = on;
    Q_EMIT liveScriptChanged();
  });
  liveBar->addWidget(liveEnableCheck_);
  liveBar->addStretch();

  auto* seedBtn = new QPushButton(QStringLiteral("Insert Template"), livePage);
  connect(seedBtn, &QPushButton::clicked, this, [this]() {
    const auto tmpl = iota::script::defaultLiveScriptTemplate();
    liveEditor_->setPlainText(QString::fromUtf8(tmpl.data(), static_cast<qsizetype>(tmpl.size())));
  });
  liveBar->addWidget(seedBtn);
  liveLayout->addLayout(liveBar);

  liveEditor_ = new CodeEditorWidget(CodeLanguage::Lua, livePage);
  connect(liveEditor_, &QPlainTextEdit::textChanged, this, [this]() {
    if (loadingLive_ || !project_) return;
    project_->metadata.liveScriptCode = liveEditor_->toPlainText().toStdString();
    Q_EMIT liveScriptChanged();
  });
  liveLayout->addWidget(liveEditor_, 1);

  tabs_->addTab(livePage, QStringLiteral("Live Hook"));
  root->addWidget(tabs_, 1);

  auto* runShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Return")), autoPage);
  runShortcut->setContext(Qt::WidgetWithChildrenShortcut);
  connect(runShortcut, &QShortcut::activated, this, [this]() { runAutomationScript(); });

  refreshFromProject();
}

void ScriptEditorWidget::setProject(iota::model::Project* project) {
  project_ = project;
  refreshFromProject();
}

void ScriptEditorWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  if (autoEditor_) autoEditor_->setSurfaceTokens(tokens);
  if (liveEditor_) liveEditor_->setSurfaceTokens(tokens);
  if (console_) {
    QPalette pal = console_->palette();
    pal.setColor(QPalette::Base, tokens.panelBg);
    pal.setColor(QPalette::Text, tokens.textSecondary);
    console_->setPalette(pal);
  }
}

void ScriptEditorWidget::refreshFromProject() {
  loadingLive_ = true;
  if (project_) {
    liveEnableCheck_->setChecked(project_->metadata.liveScriptEnabled);
    if (project_->metadata.liveScriptCode.empty()) {
      const auto tmpl = iota::script::defaultLiveScriptTemplate();
      liveEditor_->setPlainText(QString::fromUtf8(tmpl.data(), static_cast<qsizetype>(tmpl.size())));
    } else {
      liveEditor_->setPlainText(QString::fromStdString(project_->metadata.liveScriptCode));
    }
  } else {
    liveEnableCheck_->setChecked(false);
    liveEditor_->clear();
  }
  loadingLive_ = false;
}

iota::script::ScriptRunResult ScriptEditorWidget::runAutomationScript() {
  iota::script::ScriptRunResult res;
  if (!project_ || !autoEditor_) return res;
  iota::script::ScriptContext ctx;
  ctx.project = project_;
  ctx.activeCompIndex = sel_ ? sel_->primaryCompIdx : 0;
  ctx.selectedElemIndex = sel_ ? sel_->primaryElemIdx : -1;
  if (audio_ && audio_->hasTrack()) {
    ctx.playheadTimeSec = audio_->currentTimeSeconds();
    ctx.audioDurationSec = audio_->durationSeconds();
    ctx.audioTitle = audio_->currentTitle();
  }
  const std::string code = autoEditor_->toPlainText().toStdString();
  res = iota::script::runScript(code, ctx, "editor.lua");
  autoEditor_->setErrorLine(res.ok ? 0 : parseLuaErrorLine(res.error));
  appendLogs(res);
  if (res.ok && res.mutated) {
    Q_EMIT projectMutated(QStringLiteral("Run Lua Script"));
  }
  Q_EMIT statusMessage(res.ok
                           ? QStringLiteral("Lua script OK (%1 ms)%2")
                                 .arg(res.elapsedMs, 0, 'f', 2)
                                 .arg(res.mutated ? QStringLiteral(" · modified project") : QString{})
                           : QStringLiteral("Lua error: %1").arg(QString::fromStdString(res.error)));
  return res;
}

void ScriptEditorWidget::loadStarterScript(int index) {
  const auto& list = iota::script::bundledStarterScripts();
  if (index < 0 || index >= static_cast<int>(list.size())) return;
  autoEditor_->setPlainText(QString::fromStdString(list[static_cast<size_t>(index)].code));
  autoEditor_->setErrorLine(0);
  if (console_) {
    console_->appendPlainText(QStringLiteral("[Loaded] %1").arg(QString::fromStdString(list[static_cast<size_t>(index)].filename)));
  }
}

void ScriptEditorWidget::appendLogs(const iota::script::ScriptRunResult& res) {
  if (!console_) return;
  console_->appendPlainText(QStringLiteral("--- Script (%1, %2 ms) ---")
                                .arg(res.ok ? QStringLiteral("OK") : QStringLiteral("ERROR"))
                                .arg(res.elapsedMs, 0, 'f', 2));
  for (const auto& entry : res.logs) {
    const char* prefix = (entry.level == iota::script::ScriptLogEntry::Level::Warn)
                             ? "[WARN] "
                             : (entry.level == iota::script::ScriptLogEntry::Level::Error ? "[ERR] " : "");
    console_->appendPlainText(QString::fromUtf8(prefix) + QString::fromStdString(entry.text));
  }
  if (!res.ok && !res.error.empty()) {
    console_->appendPlainText(QStringLiteral("[ERROR] ") + QString::fromStdString(res.error));
  }
}

}  // namespace iota::studio_qt
