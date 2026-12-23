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

#include <QByteArray>
#include <QDockWidget>
#include <QMainWindow>
#include <QObject>
#include <QString>
#include <QStringList>

#include <unordered_map>
#include <vector>

class QAction;
class QWidget;

#ifdef IOTA_QT_USE_ADS
namespace ads {
class CDockManager;
class CDockWidget;
}  // namespace ads
#endif

namespace iota::studio_qt {

/// Docking shell abstraction backed by Qt Advanced Docking System (ADS) v5.1.1
/// when IOTA_QT_USE_ADS is enabled, or native QDockWidget as a compile-time fallback.
/// All ADS headers remain confined to workspace_dock_manager.cpp.
class WorkspaceDockManager : public QObject {
  Q_OBJECT

 public:
  explicit WorkspaceDockManager(QMainWindow* mainWindow, QObject* parent = nullptr);

  void setCentralWidget(QWidget* content, const QString& title = QStringLiteral("Viewport"));
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);

  QWidget* registerPanel(const QString& id,
                         const QString& title,
                         QWidget* content,
                         Qt::DockWidgetArea defaultArea,
                         bool initiallyVisible = true);

  void showPanel(const QString& id, bool visible);
  [[nodiscard]] bool isPanelVisible(const QString& id) const;
  void tabifyPanels(const QString& firstId, const QString& secondId);
  void raisePanel(const QString& id);

  [[nodiscard]] QWidget* panelWrapper(const QString& id) const;
  [[nodiscard]] QAction* toggleViewAction(const QString& id) const;
  [[nodiscard]] QStringList panelIds() const;

  [[nodiscard]] QByteArray saveLayout() const;
  bool restoreLayout(const QByteArray& state);
  void resetDefaultLayout();

  void applyWorkspacePreset(const QString& presetName);
  [[nodiscard]] static QStringList builtinWorkspacePresets();
  void saveCustomWorkspace(const QString& name) const;
  bool restoreCustomWorkspace(const QString& name);
  [[nodiscard]] QStringList customWorkspaceNames() const;
  bool deleteCustomWorkspace(const QString& name);

 Q_SIGNALS:
  void panelVisibilityChanged(const QString& id, bool visible);

 private:
  struct PanelEntry {
    QString id;
    QString title;
    QString tabRootId;
    QWidget* content = nullptr;
    QDockWidget* nativeDock = nullptr;
#ifdef IOTA_QT_USE_ADS
    ads::CDockWidget* adsDock = nullptr;
#endif
    Qt::DockWidgetArea defaultArea = Qt::LeftDockWidgetArea;
    bool defaultVisible = true;
  };

  PanelEntry* findEntry(const QString& id);
  const PanelEntry* findEntry(const QString& id) const;
  QString resolveTabRoot(const QString& id) const;

  QMainWindow* mainWindow_ = nullptr;
#ifdef IOTA_QT_USE_ADS
  ads::CDockManager* adsManager_ = nullptr;
  ads::CDockWidget* centralDock_ = nullptr;
#endif
  std::vector<PanelEntry> panels_;
  std::unordered_map<QString, size_t> indexById_;
};

}  // namespace iota::studio_qt
