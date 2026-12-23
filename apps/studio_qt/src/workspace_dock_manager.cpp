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
#include <QWidget>

namespace iota::studio_qt {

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

}  // namespace iota::studio_qt
