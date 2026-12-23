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

#include "workspace_dock_manager.hpp"

#include <QAction>
#include <QSettings>
#include <QWidget>

namespace iota::studio_qt {

namespace {
constexpr const char* kWsSettingsOrg = "ANM Labs";
constexpr const char* kWsSettingsApp = "Iota Studio";
constexpr const char* kWsPrefix = "workspaces/";
}  // namespace

WorkspaceDockManager::WorkspaceDockManager(QMainWindow* mainWindow, QObject* parent)
    : QObject(parent), mainWindow_(mainWindow) {
  if (mainWindow_) {
    mainWindow_->setDockNestingEnabled(true);
    mainWindow_->setDockOptions(QMainWindow::AllowNestedDocks |
                                QMainWindow::AllowTabbedDocks |
                                QMainWindow::AnimatedDocks);
  }
}

QDockWidget* WorkspaceDockManager::registerPanel(const QString& id,
                                                 const QString& title,
                                                 QWidget* content,
                                                 Qt::DockWidgetArea defaultArea,
                                                 bool initiallyVisible) {
  if (!mainWindow_ || !content) {
    return nullptr;
  }
  if (auto* existing = dockWidget(id)) {
    return existing;
  }

  auto* dock = new QDockWidget(title, mainWindow_);
  dock->setObjectName(QStringLiteral("dock_") + id);
  dock->setWidget(content);
  dock->setAllowedAreas(Qt::AllDockWidgetAreas);
  dock->setFeatures(QDockWidget::DockWidgetClosable |
                    QDockWidget::DockWidgetMovable |
                    QDockWidget::DockWidgetFloatable);

  mainWindow_->addDockWidget(defaultArea, dock);
  dock->setVisible(initiallyVisible);

  connect(dock, &QDockWidget::visibilityChanged, this, [this, id](bool visible) {
    Q_EMIT panelVisibilityChanged(id, visible);
  });

  const size_t idx = panels_.size();
  panels_.push_back({id, title, dock, defaultArea, initiallyVisible});
  indexById_[id] = idx;
  return dock;
}

void WorkspaceDockManager::showPanel(const QString& id, bool visible) {
  if (auto* dock = dockWidget(id)) {
    dock->setVisible(visible);
    if (visible) {
      dock->raise();
    }
  }
}

bool WorkspaceDockManager::isPanelVisible(const QString& id) const {
  if (auto* dock = dockWidget(id)) {
    return dock->isVisible();
  }
  return false;
}

void WorkspaceDockManager::tabifyPanels(const QString& firstId, const QString& secondId) {
  auto* first = dockWidget(firstId);
  auto* second = dockWidget(secondId);
  if (mainWindow_ && first && second) {
    mainWindow_->tabifyDockWidget(first, second);
  }
}

QDockWidget* WorkspaceDockManager::dockWidget(const QString& id) const {
  const auto it = indexById_.find(id);
  if (it == indexById_.end()) {
    return nullptr;
  }
  return panels_[it->second].dock;
}

QAction* WorkspaceDockManager::toggleViewAction(const QString& id) const {
  if (auto* dock = dockWidget(id)) {
    return dock->toggleViewAction();
  }
  return nullptr;
}

QStringList WorkspaceDockManager::panelIds() const {
  QStringList ids;
  ids.reserve(static_cast<qsizetype>(panels_.size()));
  for (const auto& entry : panels_) {
    ids.push_back(entry.id);
  }
  return ids;
}

QByteArray WorkspaceDockManager::saveLayout() const {
  return mainWindow_ ? mainWindow_->saveState() : QByteArray{};
}

bool WorkspaceDockManager::restoreLayout(const QByteArray& state) {
  if (!mainWindow_ || state.isEmpty()) {
    return false;
  }
  return mainWindow_->restoreState(state);
}

void WorkspaceDockManager::resetDefaultLayout() {
  if (!mainWindow_) {
    return;
  }
  for (const auto& entry : panels_) {
    if (!entry.dock) continue;
    entry.dock->setFloating(false);
    mainWindow_->addDockWidget(entry.defaultArea, entry.dock);
    entry.dock->setVisible(entry.defaultVisible);
  }
}

QStringList WorkspaceDockManager::builtinWorkspacePresets() {
  return {QStringLiteral("Default"), QStringLiteral("Animation"), QStringLiteral("Shader & Code")};
}

void WorkspaceDockManager::applyWorkspacePreset(const QString& presetName) {
  if (!mainWindow_) return;
  for (const auto& entry : panels_) {
    if (!entry.dock) continue;
    entry.dock->setFloating(false);
    mainWindow_->addDockWidget(entry.defaultArea, entry.dock);
  }
  if (presetName == QStringLiteral("Animation")) {
    showPanel(QStringLiteral("project"), false);
    showPanel(QStringLiteral("assets"), false);
    showPanel(QStringLiteral("shader_editor"), false);
    showPanel(QStringLiteral("script_editor"), false);
    showPanel(QStringLiteral("docs"), false);
    showPanel(QStringLiteral("soundkeys"), false);
    showPanel(QStringLiteral("inspector"), true);
    showPanel(QStringLiteral("timeline"), true);
    showPanel(QStringLiteral("graph_editor"), true);
    dockWidget(QStringLiteral("graph_editor"))->raise();
    return;
  }
  if (presetName == QStringLiteral("Shader & Code")) {
    showPanel(QStringLiteral("project"), false);
    showPanel(QStringLiteral("assets"), true);
    showPanel(QStringLiteral("inspector"), false);
    showPanel(QStringLiteral("soundkeys"), false);
    showPanel(QStringLiteral("timeline"), true);
    showPanel(QStringLiteral("graph_editor"), false);
    showPanel(QStringLiteral("docs"), true);
    showPanel(QStringLiteral("shader_editor"), true);
    showPanel(QStringLiteral("script_editor"), true);
    dockWidget(QStringLiteral("shader_editor"))->raise();
    return;
  }
  resetDefaultLayout();
  if (auto* insp = dockWidget(QStringLiteral("inspector"))) insp->raise();
  if (auto* proj = dockWidget(QStringLiteral("project"))) proj->raise();
  if (auto* tl = dockWidget(QStringLiteral("timeline"))) tl->raise();
}

void WorkspaceDockManager::saveCustomWorkspace(const QString& name) const {
  if (!mainWindow_ || name.trimmed().isEmpty()) return;
  QSettings s(kWsSettingsOrg, kWsSettingsApp);
  s.setValue(QString::fromLatin1(kWsPrefix) + name.trimmed(), saveLayout());
}

bool WorkspaceDockManager::restoreCustomWorkspace(const QString& name) {
  if (!mainWindow_ || name.trimmed().isEmpty()) return false;
  QSettings s(kWsSettingsOrg, kWsSettingsApp);
  const QByteArray data = s.value(QString::fromLatin1(kWsPrefix) + name.trimmed()).toByteArray();
  return !data.isEmpty() && restoreLayout(data);
}

QStringList WorkspaceDockManager::customWorkspaceNames() const {
  QSettings s(kWsSettingsOrg, kWsSettingsApp);
  s.beginGroup(QStringLiteral("workspaces"));
  QStringList names = s.childKeys();
  s.endGroup();
  names.sort();
  return names;
}

bool WorkspaceDockManager::deleteCustomWorkspace(const QString& name) {
  if (name.trimmed().isEmpty()) return false;
  QSettings s(kWsSettingsOrg, kWsSettingsApp);
  const QString key = QString::fromLatin1(kWsPrefix) + name.trimmed();
  if (!s.contains(key)) return false;
  s.remove(key);
  return true;
}

}  // namespace iota::studio_qt
