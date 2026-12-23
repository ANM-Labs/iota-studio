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

#include "preferences_dialog.hpp"
#include "preview_render_host.hpp"
#include "qt_clipboard.hpp"
#include "theme_manager.hpp"

#include "iota/audio/audio_engine.hpp"
#include "iota/editor_core/clipboard_service.hpp"
#include "iota/editor_core/command_registry.hpp"
#include "iota/editor_core/document_store.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/editor_core/transport_controller.hpp"
#include "iota/preset_io/project_manager.hpp"
#ifdef IOTA_ENABLE_VIDEO_EXPORT
#include "export_render_runner.hpp"
#endif
#ifdef IOTA_ENABLE_MCP
#include "iota/mcp/live_bridge.hpp"
#endif

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>

#include <filesystem>
#include <unordered_map>
#include <vector>

class QAction;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QToolButton;
class QTreeWidget;
class QWidget;

namespace iota::studio_qt {

class AssetBrowserPanel;
class DocsWidget;
class GraphEditorWidget;
class HierarchyPanel;
class PropertyInspectorWidget;
class ScriptEditorWidget;
class ShaderEditorWidget;
class SoundKeysWidget;
class TimelineWidget;
class ViewportGLWidget;
class WorkspaceDockManager;

class StudioMainWindow : public QMainWindow {
  Q_OBJECT

 public:
  explicit StudioMainWindow(ThemeManager& themeManager, QWidget* parent = nullptr);
  ~StudioMainWindow() override;

  bool openProjectFile(const std::filesystem::path& path);
  void loadStarterProject();

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  void setupCommands();
  void setupUi();
  void setupMenusAndToolbar();
  void setupRenderLoop();
  void applyThemeTokens(const EditorSurfaceTokens& tokens);

  void refreshWindowTitle();
  void refreshCompositionViews(bool reloadHierarchy = true);
  void refreshInspectorSummary();
  void refreshCommandStates();
  void updatePlayButtonVisual();
  void updateTimecodeAndHud();

  void actionNewProject();
  void actionOpenProject();
  void actionOpenProjectManager();
  void actionOpenPreferences();
  void actionOpenCommandPalette();
  void applyShortcutOverrides();
  void rebuildWorkspacesMenu(QMenu* menu);
  void actionOpenAudio();
  void actionLoadTestTone();
  void actionSaveProject();
  void actionSaveProjectAs();
  void actionExportVideo();
  void actionUndo();
  void actionRedo();
  void actionEditCommand(const std::string& commandId);
  void actionTimelineCommand(const std::string& commandId);
  void actionResetSimulation();
  void actionTogglePlayPause();
  void actionStop();
  void actionStepFrames(int delta);
  void openSecondaryViewport();
  void showAboutDialog();

  void onRenderTick();
  void saveWindowSettings() const;
  void restoreWindowSettings();
  void recordProjectInLibrary(const std::filesystem::path& path);
#ifdef IOTA_ENABLE_MCP
  bool enableMcpLiveBridge();
  void disableMcpLiveBridge(const QString& reason = {});
  void pollMcpLiveBridge();
#endif

  friend class QtLiveBridgeHost;

  ThemeManager& theme_;
  StudioPreferences prefs_;
  iota::preset_io::ProjectLibrary projectLibrary_;

  // Phase 0 UI-independent services
  iota::editor_core::DocumentStore document_;
  iota::editor_core::ElementSelection selection_;
  iota::editor_core::KeyframeSelection keySelection_;
  iota::editor_core::ViewportTargetState viewportTarget_;
  iota::editor_core::ClipboardService clipboard_;
  QtSystemClipboard sysClipboard_;
  iota::editor_core::TransportController transport_;
  iota::editor_core::CommandRegistry commands_;
  iota::audio::AudioEngine audio_;

  // Persistent offscreen GL 4.5 host (decoupled from volatile viewports)
  PreviewRenderHost renderHost_;
  WorkspaceDockManager* dockManager_ = nullptr;

  ViewportGLWidget* viewport_ = nullptr;
  std::vector<QPointer<QWidget>> secondaryViewports_;

  HierarchyPanel* hierarchyPanel_ = nullptr;
  AssetBrowserPanel* assetBrowserPanel_ = nullptr;
  PropertyInspectorWidget* inspectorPanel_ = nullptr;
  SoundKeysWidget* soundKeysPanel_ = nullptr;
  ShaderEditorWidget* shaderEditorPanel_ = nullptr;
  ScriptEditorWidget* scriptEditorPanel_ = nullptr;
  DocsWidget* docsPanel_ = nullptr;
  TimelineWidget* timelinePanel_ = nullptr;
  GraphEditorWidget* graphEditorPanel_ = nullptr;
  QComboBox* compCombo_ = nullptr;
  QToolButton* lockPinBtn_ = nullptr;
  QComboBox* resCombo_ = nullptr;
  QLabel* timecodeLabel_ = nullptr;
  QLabel* statusStatsLabel_ = nullptr;
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  ExportRenderRunner exportRunner_;
  QProgressBar* exportProgressBar_ = nullptr;
  QPushButton* exportCancelBtn_ = nullptr;
#endif
#ifdef IOTA_ENABLE_MCP
  iota::mcp::LiveBridgeHost mcpBridgeHost_;
  std::filesystem::path mcpOriginalProjectPath_;
  QAction* actMcpToggle_ = nullptr;
#endif

  QAction* actUndo_ = nullptr;
  QAction* actRedo_ = nullptr;
  QAction* actSave_ = nullptr;
  QAction* actPlayPause_ = nullptr;
  QAction* actShowHud_ = nullptr;
  QMenu* workspacesMenu_ = nullptr;
  std::unordered_map<std::string, QAction*> commandActions_;
  std::unordered_map<std::string, QString> shortcutOverrides_;

  QTimer renderTimer_;
  QElapsedTimer frameClock_;
  qint64 lastTickNs_ = 0;
  qint64 lastLabelUpdateNs_ = 0;
  int previewWidth_ = 1280;
  int previewHeight_ = 720;
  int targetFps_ = 60;
  bool shutDown_ = false;
  bool updatingUi_ = false;
};

}  // namespace iota::studio_qt
