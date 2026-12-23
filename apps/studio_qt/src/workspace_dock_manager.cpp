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
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QSettings>
#include <QSplitter>
#include <QStyle>
#include <QSvgRenderer>
#include <QWidget>

#ifdef IOTA_QT_USE_ADS
// ADS headers use bare Qt keywords (signals/slots/emit); scope compat macros strictly here
// so QT_NO_KEYWORDS remains enforced across the rest of apps/studio_qt.
#ifndef signals
#define IOTA_TEMP_DEF_SIGNALS
#define signals Q_SIGNALS
#endif
#ifndef slots
#define IOTA_TEMP_DEF_SLOTS
#define slots Q_SLOTS
#endif
#ifndef emit
#define IOTA_TEMP_DEF_EMIT
#define emit Q_EMIT
#endif

#include <DockAreaWidget.h>
#include <DockManager.h>
#include <DockWidget.h>
#include <IconProvider.h>

#ifdef IOTA_TEMP_DEF_SIGNALS
#undef signals
#undef IOTA_TEMP_DEF_SIGNALS
#endif
#ifdef IOTA_TEMP_DEF_SLOTS
#undef slots
#undef IOTA_TEMP_DEF_SLOTS
#endif
#ifdef IOTA_TEMP_DEF_EMIT
#undef emit
#undef IOTA_TEMP_DEF_EMIT
#endif
#endif

namespace iota::studio_qt {

namespace {
constexpr const char* kWsSettingsOrg = "ANM Labs";
constexpr const char* kWsSettingsApp = "Iota Studio";
#ifdef IOTA_QT_USE_ADS
constexpr const char* kWsGroup = "workspaces_ads_v1";
constexpr const char* kWsPrefix = "workspaces_ads_v1/";
constexpr int kAdsStateVersion = 1;

ads::DockWidgetArea toAdsArea(Qt::DockWidgetArea area) {
  switch (area) {
    case Qt::RightDockWidgetArea:
      return ads::RightDockWidgetArea;
    case Qt::TopDockWidgetArea:
      return ads::TopDockWidgetArea;
    case Qt::BottomDockWidgetArea:
      return ads::BottomDockWidgetArea;
    case Qt::LeftDockWidgetArea:
    default:
      return ads::LeftDockWidgetArea;
  }
}

QIcon renderTintedSvg(const char* svgData, const QColor& color, int size = 16) {
  QString xml = QString::fromUtf8(svgData);
  xml.replace(QStringLiteral("#COLOR#"), color.name());
  QSvgRenderer renderer(xml.toUtf8());
  QPixmap pm(size, size);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing, true);
  renderer.render(&p);
  return QIcon(pm);
}

QString buildAdsStylesheet(const EditorSurfaceTokens& t) {
  return QStringLiteral(
             "ads--CDockContainerWidget {"
             "  background: %1;"
             "}"
             "ads--CDockContainerWidget > QSplitter {"
             "  padding: 0px;"
             "}"
             "ads--CDockSplitter::handle {"
             "  background: %2;"
             "}"
             "ads--CDockSplitter::handle:horizontal {"
             "  width: 3px;"
             "}"
             "ads--CDockSplitter::handle:vertical {"
             "  height: 3px;"
             "}"
             "ads--CDockSplitter::handle:hover {"
             "  background: %3;"
             "}"
             "ads--CDockAreaWidget {"
             "  background: %4;"
             "  border: 1px solid %2;"
             "}"
             "ads--CDockAreaTitleBar {"
             "  background: %5;"
             "  border-bottom: 1px solid %2;"
             "  min-height: 24px;"
             "  padding: 0px 2px;"
             "}"
             "ads--CDockAreaWidget #tabsMenuButton::menu-indicator {"
             "  image: none;"
             "}"
             "ads--CDockWidgetTab {"
             "  background: %5;"
             "  border-right: 1px solid %2;"
             "  border-top: 2px solid transparent;"
             "  padding: 2px 8px;"
             "  min-height: 22px;"
             "}"
             "ads--CDockWidgetTab:hover {"
             "  background: %6;"
             "}"
             "ads--CDockWidgetTab[activeTab=\"true\"] {"
             "  background: %4;"
             "  border-top: 2px solid %3;"
             "}"
             "ads--CDockWidgetTab[focused=\"true\"][activeTab=\"true\"] {"
             "  border-top: 2px solid %7;"
             "}"
             "ads--CDockWidgetTab QLabel {"
             "  color: %8;"
             "  font-weight: 500;"
             "}"
             "ads--CDockWidgetTab[activeTab=\"true\"] QLabel {"
             "  color: %9;"
             "  font-weight: 600;"
             "}"
             "ads--CDockWidget {"
             "  background: %4;"
             "  border: none;"
             "}"
             "ads--CTitleBarButton, #tabCloseButton {"
             "  background: transparent;"
             "  border: none;"
             "  border-radius: 3px;"
             "  padding: 1px;"
             "}"
             "ads--CTitleBarButton:hover, #tabCloseButton:hover {"
             "  background: %10;"
             "}"
             "ads--CFloatingWidgetTitleBar {"
             "  background: %5;"
             "  border-bottom: 1px solid %2;"
             "}"
             "ads--CAutoHideSideBar {"
             "  background: %5;"
             "  border: none;"
             "}")
      .arg(t.canvasBg.name(),
           t.borderSubtle.name(),
           t.accentPrimary.name(),
           t.panelBg.name(),
           t.headerBg.name(),
           t.panelElevatedBg.name(),
           t.accentHover.name(),
           t.textSecondary.name(),
           t.textPrimary.name(),
           t.accentMuted.name());
}
#else
constexpr const char* kWsGroup = "workspaces";
constexpr const char* kWsPrefix = "workspaces/";
#endif

}  // namespace

WorkspaceDockManager::WorkspaceDockManager(QMainWindow* mainWindow, QObject* parent)
    : QObject(parent), mainWindow_(mainWindow) {
  if (!mainWindow_) {
    return;
  }
#ifdef IOTA_QT_USE_ADS
  // Config flags must be set before instantiating CDockManager.
  ads::CDockManager::setConfigFlag(ads::CDockManager::OpaqueSplitterResize, true);
  ads::CDockManager::setConfigFlag(ads::CDockManager::FocusHighlighting, true);
  ads::CDockManager::setConfigFlag(ads::CDockManager::ActiveTabHasCloseButton, true);
  ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasTabsMenuButton, true);
  ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaDynamicTabsMenuButtonVisibility, true);
  ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasUndockButton, true);
  ads::CDockManager::setConfigFlag(ads::CDockManager::MiddleMouseButtonClosesTab, true);
  ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasCloseButton, false);
  ads::CDockManager::setConfigFlag(ads::CDockManager::XmlCompressionEnabled, false);

  adsManager_ = new ads::CDockManager(mainWindow_);
  setSurfaceTokens(makeDarkSurfaceTokens());
#else
  mainWindow_->setDockNestingEnabled(true);
  mainWindow_->setDockOptions(QMainWindow::AllowNestedDocks |
                              QMainWindow::AllowTabbedDocks |
                              QMainWindow::AnimatedDocks);
#endif
}

void WorkspaceDockManager::setCentralWidget(QWidget* content, const QString& title) {
  if (!mainWindow_ || !content) {
    return;
  }
#ifdef IOTA_QT_USE_ADS
  if (!adsManager_) return;
  centralDock_ = new ads::CDockWidget(adsManager_, title);
  centralDock_->setObjectName(QStringLiteral("dock_central_viewport"));
  centralDock_->setWidget(content, ads::CDockWidget::ForceNoScrollArea);
  centralDock_->setFeature(ads::CDockWidget::DockWidgetClosable, false);
  centralDock_->setFeature(ads::CDockWidget::DockWidgetMovable, false);
  centralDock_->setFeature(ads::CDockWidget::DockWidgetFloatable, false);
  adsManager_->setCentralWidget(centralDock_);
#else
  Q_UNUSED(title);
  mainWindow_->setCentralWidget(content);
#endif
}

void WorkspaceDockManager::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
#ifdef IOTA_QT_USE_ADS
  if (!adsManager_) return;
  auto& icons = ads::CDockManager::iconProvider();
  constexpr const char* kCloseSvg =
      "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'>"
      "<path d='M4 4l8 8M12 4l-8 8' stroke='#COLOR#' stroke-width='1.7' stroke-linecap='round'/></svg>";
  constexpr const char* kUndockSvg =
      "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16' fill='none'>"
      "<rect x='3' y='5' width='8' height='8' rx='1' stroke='#COLOR#' stroke-width='1.4'/>"
      "<path d='M6 5V3h7v7h-2' stroke='#COLOR#' stroke-width='1.4' stroke-linecap='round' stroke-linejoin='round'/></svg>";
  constexpr const char* kMenuSvg =
      "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'>"
      "<path d='M4 6l4 4 4-4' fill='none' stroke='#COLOR#' stroke-width='1.6' stroke-linecap='round' stroke-linejoin='round'/></svg>";

  const QIcon closeIcon = renderTintedSvg(kCloseSvg, tokens.textSecondary);
  icons.registerCustomIcon(ads::TabCloseIcon, closeIcon);
  icons.registerCustomIcon(ads::DockAreaCloseIcon, closeIcon);
  icons.registerCustomIcon(ads::DockAreaUndockIcon, renderTintedSvg(kUndockSvg, tokens.textSecondary));
  icons.registerCustomIcon(ads::DockAreaMenuIcon, renderTintedSvg(kMenuSvg, tokens.textSecondary));

  adsManager_->setStyleSheet(buildAdsStylesheet(tokens));
  adsManager_->style()->unpolish(adsManager_);
  adsManager_->style()->polish(adsManager_);
  adsManager_->update();
#else
  Q_UNUSED(tokens);
#endif
}

QWidget* WorkspaceDockManager::registerPanel(const QString& id,
                                             const QString& title,
                                             QWidget* content,
                                             Qt::DockWidgetArea defaultArea,
                                             bool initiallyVisible) {
  if (!mainWindow_ || !content) {
    return nullptr;
  }
  if (auto* existing = panelWrapper(id)) {
    return existing;
  }

  PanelEntry entry;
  entry.id = id;
  entry.title = title;
  entry.content = content;
  entry.defaultArea = defaultArea;
  entry.defaultVisible = initiallyVisible;

#ifdef IOTA_QT_USE_ADS
  auto* dock = new ads::CDockWidget(adsManager_, title);
  dock->setObjectName(QStringLiteral("dock_") + id);
  dock->setWidget(content, ads::CDockWidget::ForceNoScrollArea);
  dock->setMinimumSizeHintMode(ads::CDockWidget::MinimumSizeHintFromDockWidget);
  adsManager_->addDockWidget(toAdsArea(defaultArea), dock);
  if (!initiallyVisible) {
    dock->toggleView(false);
  }
  connect(dock, &ads::CDockWidget::viewToggled, this, [this, id](bool open) {
    Q_EMIT panelVisibilityChanged(id, open);
  });
  entry.adsDock = dock;
  QWidget* wrapper = dock;
#else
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
  entry.nativeDock = dock;
  QWidget* wrapper = dock;
#endif

  const size_t idx = panels_.size();
  panels_.push_back(std::move(entry));
  indexById_[id] = idx;
  return wrapper;
}

void WorkspaceDockManager::showPanel(const QString& id, bool visible) {
  auto* entry = findEntry(id);
  if (!entry) return;
#ifdef IOTA_QT_USE_ADS
  if (entry->adsDock) {
    entry->adsDock->toggleView(visible);
    if (visible) {
      entry->adsDock->raise();
      entry->adsDock->setAsCurrentTab();
    }
  }
#else
  if (entry->nativeDock) {
    entry->nativeDock->setVisible(visible);
    if (visible) entry->nativeDock->raise();
  }
#endif
}

bool WorkspaceDockManager::isPanelVisible(const QString& id) const {
  const auto* entry = findEntry(id);
  if (!entry) return false;
#ifdef IOTA_QT_USE_ADS
  return entry->adsDock && !entry->adsDock->isClosed();
#else
  return entry->nativeDock && entry->nativeDock->isVisible();
#endif
}

void WorkspaceDockManager::tabifyPanels(const QString& firstId, const QString& secondId) {
  const QString rootId = resolveTabRoot(firstId);
  auto* root = findEntry(rootId);
  auto* second = findEntry(secondId);
  if (!root || !second || root == second) return;

  second->tabRootId = rootId;
#ifdef IOTA_QT_USE_ADS
  if (adsManager_ && root->adsDock && second->adsDock) {
    auto* area = root->adsDock->dockAreaWidget();
    if (area) {
      const bool wasOpen = !second->adsDock->isClosed();
      adsManager_->addDockWidgetTabToArea(second->adsDock, area);
      if (!wasOpen) {
        second->adsDock->toggleView(false);
      }
      root->adsDock->setAsCurrentTab();
    }
  }
#else
  if (mainWindow_ && root->nativeDock && second->nativeDock) {
    mainWindow_->tabifyDockWidget(root->nativeDock, second->nativeDock);
    root->nativeDock->raise();
  }
#endif
}

void WorkspaceDockManager::raisePanel(const QString& id) {
  const auto* entry = findEntry(id);
  if (!entry) return;
#ifdef IOTA_QT_USE_ADS
  if (entry->adsDock && !entry->adsDock->isClosed()) {
    entry->adsDock->setAsCurrentTab();
    entry->adsDock->raise();
  }
#else
  if (entry->nativeDock && entry->nativeDock->isVisible()) {
    entry->nativeDock->raise();
  }
#endif
}

QWidget* WorkspaceDockManager::panelWrapper(const QString& id) const {
  const auto* entry = findEntry(id);
  if (!entry) return nullptr;
#ifdef IOTA_QT_USE_ADS
  return entry->adsDock;
#else
  return entry->nativeDock;
#endif
}

QAction* WorkspaceDockManager::toggleViewAction(const QString& id) const {
  const auto* entry = findEntry(id);
  if (!entry) return nullptr;
#ifdef IOTA_QT_USE_ADS
  return entry->adsDock ? entry->adsDock->toggleViewAction() : nullptr;
#else
  return entry->nativeDock ? entry->nativeDock->toggleViewAction() : nullptr;
#endif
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
#ifdef IOTA_QT_USE_ADS
  return adsManager_ ? adsManager_->saveState(kAdsStateVersion) : QByteArray{};
#else
  return mainWindow_ ? mainWindow_->saveState() : QByteArray{};
#endif
}

bool WorkspaceDockManager::restoreLayout(const QByteArray& state) {
  if (state.isEmpty()) return false;
#ifdef IOTA_QT_USE_ADS
  return adsManager_ ? adsManager_->restoreState(state, kAdsStateVersion) : false;
#else
  return mainWindow_ ? mainWindow_->restoreState(state) : false;
#endif
}

void WorkspaceDockManager::resetDefaultLayout() {
  if (!mainWindow_) return;
#ifdef IOTA_QT_USE_ADS
  if (!adsManager_) return;

  // 1. Place all root panels into their default outer areas cleanly.
  for (const auto& entry : panels_) {
    if (!entry.adsDock || !entry.tabRootId.isEmpty()) continue;
    adsManager_->removeDockWidget(entry.adsDock);
    adsManager_->addDockWidget(toAdsArea(entry.defaultArea), entry.adsDock);
    entry.adsDock->toggleView(true);
  }

  // 2. Attach tabbed children strictly inside their group root's dock area.
  for (const auto& entry : panels_) {
    if (!entry.adsDock || entry.tabRootId.isEmpty()) continue;
    const auto* root = findEntry(entry.tabRootId);
    if (!root || !root->adsDock || !root->adsDock->dockAreaWidget()) continue;
    adsManager_->removeDockWidget(entry.adsDock);
    adsManager_->addDockWidgetTabToArea(entry.adsDock, root->adsDock->dockAreaWidget());
    entry.adsDock->toggleView(true);
  }

  // 3. Apply initial visibility flags and activate primary tabs.
  for (const auto& entry : panels_) {
    if (entry.adsDock) {
      entry.adsDock->toggleView(entry.defaultVisible);
    }
  }
  raisePanel(QStringLiteral("project"));
  raisePanel(QStringLiteral("inspector"));
  raisePanel(QStringLiteral("timeline"));

  // 4. Set clean initial splitter proportions (Left ~260 / Center ~820 / Right ~360; Top ~620 / Bottom ~260).
  const auto applySizes = [](ads::CDockAreaWidget* area, const QList<int>& desired, Qt::Orientation orient) {
    if (!area) return;
    QWidget* p = area->parentWidget();
    while (p) {
      if (auto* sp = qobject_cast<QSplitter*>(p)) {
        if (sp->orientation() == orient && sp->count() == desired.size()) {
          sp->setSizes(desired);
          return;
        }
      }
      p = p->parentWidget();
    }
  };
  if (const auto* proj = findEntry(QStringLiteral("project")); proj && proj->adsDock) {
    applySizes(proj->adsDock->dockAreaWidget(), {260, 820, 360}, Qt::Horizontal);
  }
  if (const auto* tl = findEntry(QStringLiteral("timeline")); tl && tl->adsDock) {
    applySizes(tl->adsDock->dockAreaWidget(), {620, 260}, Qt::Vertical);
  }
#else
  for (const auto& entry : panels_) {
    if (!entry.nativeDock) continue;
    entry.nativeDock->setFloating(false);
    mainWindow_->addDockWidget(entry.defaultArea, entry.nativeDock);
    entry.nativeDock->setVisible(entry.defaultVisible);
  }
#endif
}

QStringList WorkspaceDockManager::builtinWorkspacePresets() {
  return {QStringLiteral("Default"), QStringLiteral("Animation"), QStringLiteral("Shader & Code")};
}

void WorkspaceDockManager::applyWorkspacePreset(const QString& presetName) {
  if (!mainWindow_) return;
  resetDefaultLayout();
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
    raisePanel(QStringLiteral("graph_editor"));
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
    raisePanel(QStringLiteral("shader_editor"));
    return;
  }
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
  s.beginGroup(QString::fromLatin1(kWsGroup));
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

WorkspaceDockManager::PanelEntry* WorkspaceDockManager::findEntry(const QString& id) {
  const auto it = indexById_.find(id);
  return (it == indexById_.end()) ? nullptr : &panels_[it->second];
}

const WorkspaceDockManager::PanelEntry* WorkspaceDockManager::findEntry(const QString& id) const {
  const auto it = indexById_.find(id);
  return (it == indexById_.end()) ? nullptr : &panels_[it->second];
}

QString WorkspaceDockManager::resolveTabRoot(const QString& id) const {
  QString cur = id;
  for (int guard = 0; guard < 16; ++guard) {
    const auto* e = findEntry(cur);
    if (!e || e->tabRootId.isEmpty()) return cur;
    cur = e->tabRootId;
  }
  return cur;
}

}  // namespace iota::studio_qt
