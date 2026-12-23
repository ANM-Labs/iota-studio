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

#include "studio_main_window.hpp"

#include "asset_browser_panel.hpp"
#include "command_palette_dialog.hpp"
#include "docs_widget.hpp"
#include "graph_editor_widget.hpp"
#include "hierarchy_panel.hpp"
#include "project_manager_dialog.hpp"
#include "property_inspector_widget.hpp"
#include "script_editor_widget.hpp"
#include "shader_editor_widget.hpp"
#include "sound_keys_widget.hpp"
#include "svg_icon_engine.hpp"
#include "timeline_widget.hpp"
#include "viewport_gl_widget.hpp"
#include "workspace_dock_manager.hpp"

#include "iota/audio/audio_decoder.hpp"
#include "iota/core/utf8_path.hpp"
#include "iota/editor_core/edit_commands.hpp"
#include "iota/model/scene.hpp"
#include "iota/preset_io/preset_io.hpp"
#ifdef IOTA_ENABLE_VIDEO_EXPORT
#include "export_video_dialog.hpp"
#endif
#ifdef IOTA_ENABLE_MCP
#include "iota/editor_core/live_bridge_target.hpp"
#include "iota/mcp/mcp_server.hpp"
#include "iota/mcp/png_encode.hpp"
#endif

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <string>

namespace iota::studio_qt {

namespace {

constexpr const char* kSettingsOrg = "ANM Labs";
constexpr const char* kSettingsApp = "Iota Studio";
constexpr const char* kKeyGeometry = "window/qtGeometry";
#ifdef IOTA_QT_USE_ADS
constexpr const char* kKeyDockState = "window/adsDockState_v1";
#else
constexpr const char* kKeyDockState = "window/qtDockState";
#endif

struct ResPreset {
  const char* label;
  int width;
  int height;
};

constexpr ResPreset kResPresets[] = {
    {"1280×720", 1280, 720},
    {"1920×1080", 1920, 1080},
    {"2560×1440", 2560, 1440},
    {"3840×2160", 3840, 2160},
};

}  // namespace

StudioMainWindow::StudioMainWindow(ThemeManager& themeManager, QWidget* parent)
    : QMainWindow(parent), theme_(themeManager) {
  setWindowTitle(QStringLiteral("Iota Studio"));
  resize(1440, 900);
  prefs_.load();
  previewWidth_ = prefs_.defaultPreviewWidth;
  previewHeight_ = prefs_.defaultPreviewHeight;
  targetFps_ = prefs_.defaultTargetFps;
  projectLibrary_.load(iota::preset_io::ProjectLibrary::defaultRegistryPath());

  const QString iconPath = QCoreApplication::applicationDirPath() + QStringLiteral("/assets/icon.png");
  if (QFileInfo::exists(iconPath)) {
    setWindowIcon(QIcon(iconPath));
  }

  document_.setOnChange([this](const iota::editor_core::DocumentChangeInfo& info) {
    if (info.assetsChanged) {
      renderHost_.invalidateLocalAssets();
    }
    if (info.replaced) {
      renderHost_.setProjectBasePath(document_.currentPath());
      renderHost_.invalidateLocalAssets();
      renderHost_.resetSimulation();
      selection_.clampToProject(document_.project());
      refreshCompositionViews();
    }
    refreshWindowTitle();
    refreshInspectorSummary();
    refreshCommandStates();
  });

  setupCommands();
  setupUi();
  setupMenusAndToolbar();
  PreferencesDialog::loadShortcutOverrides(shortcutOverrides_);
  applyShortcutOverrides();

  std::string glErr;
  if (!renderHost_.initialize(&glErr)) {
    QMessageBox::critical(this, QStringLiteral("OpenGL 4.5 Initialization Failed"),
                          QStringLiteral("Failed to initialize PreviewRenderHost:\n%1")
                              .arg(QString::fromStdString(glErr)));
  }

  viewport_->setHost(&renderHost_);

  connect(&theme_, &ThemeManager::themeChanged, this,
          [this](const EditorSurfaceTokens& tokens, bool /*isDark*/) {
            applyThemeTokens(tokens);
            refreshInspectorSummary();
          });
  applyThemeTokens(theme_.tokens());

  loadStarterProject();
  restoreWindowSettings();
  setupRenderLoop();
}

StudioMainWindow::~StudioMainWindow() {
  renderTimer_.stop();
  for (auto& win : secondaryViewports_) {
    if (win) {
      win->close();
      delete win;
    }
  }
  secondaryViewports_.clear();
  audio_.pause();
#ifdef IOTA_ENABLE_MCP
  mcpBridgeHost_.stop();
#endif
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  exportRunner_.cancel();
  exportRunner_.waitForFinished();
#endif
  renderHost_.shutdown();
}

void StudioMainWindow::closeEvent(QCloseEvent* event) {
  if (!shutDown_) {
    shutDown_ = true;
    renderTimer_.stop();
    saveWindowSettings();
    for (auto& win : secondaryViewports_) {
      if (win) {
        win->close();
      }
    }
    audio_.pause();
#ifdef IOTA_ENABLE_MCP
    mcpBridgeHost_.stop();
#endif
#ifdef IOTA_ENABLE_VIDEO_EXPORT
    exportRunner_.cancel();
    exportRunner_.waitForFinished();
#endif
    renderHost_.shutdown();
  }
  QMainWindow::closeEvent(event);
}

void StudioMainWindow::setupCommands() {
  using namespace iota::editor_core::cmd;
  commands_.registerCommand({std::string(kFileNew), "New Project", "File", "Ctrl+N", nullptr,
                             [this]() { actionNewProject(); }});
  commands_.registerCommand({std::string(kFileOpen), "Open Project...", "File", "Ctrl+O", nullptr,
                             [this]() { actionOpenProject(); }});
  commands_.registerCommand({std::string(kFileSave), "Save Project", "File", "Ctrl+S", nullptr,
                             [this]() { actionSaveProject(); }});
  commands_.registerCommand({std::string(kFileSaveAs), "Save Project As...", "File", "Ctrl+Shift+S", nullptr,
                             [this]() { actionSaveProjectAs(); }});
  commands_.registerCommand({std::string(kEditUndo), "Undo", "Edit", "Ctrl+Z",
                             [this]() { return document_.undoStack().canUndo(); },
                             [this]() { actionUndo(); }});
  commands_.registerCommand({std::string(kEditRedo), "Redo", "Edit", "Ctrl+Y",
                             [this]() { return document_.undoStack().canRedo(); },
                             [this]() { actionRedo(); }});
  auto regEdit = [&](std::string_view id, const char* label, const char* shortcut) {
    const std::string idStr(id);
    commands_.registerCommand({idStr, label, "Edit", shortcut, nullptr,
                               [this, idStr]() { actionEditCommand(idStr); }});
  };
  regEdit(kEditCut, "Cut", "Ctrl+X");
  regEdit(kEditCopy, "Copy", "Ctrl+C");
  regEdit(kEditPaste, "Paste", "Ctrl+V");
  regEdit(kEditDuplicate, "Duplicate", "Ctrl+D");
  regEdit(kEditDelete, "Delete", "Delete");
  regEdit(kEditPrecompose, "Pre-Compose", "Ctrl+Shift+C");
  regEdit(kEditNudgeUp, "Move Layer Up", "Ctrl+Alt+Up");
  regEdit(kEditNudgeDown, "Move Layer Down", "Ctrl+Alt+Down");
  regEdit(kEditSplitLayer, "Split Layer at Playhead", "Ctrl+Shift+D");

  auto regTl = [&](std::string_view id, const char* label, const char* shortcut) {
    const std::string idStr(id);
    commands_.registerCommand({idStr, label, "Timeline", shortcut, nullptr,
                               [this, idStr]() { actionTimelineCommand(idStr); }});
  };
  regTl(kTimelineStepPrev10Frames, "Step Back 10 Frames", "Shift+Left");
  regTl(kTimelineStepNext10Frames, "Step Forward 10 Frames", "Shift+Right");
  regTl(kTimelineJumpPrevKey, "Jump to Previous Keyframe", "J");
  regTl(kTimelineJumpNextKey, "Jump to Next Keyframe", "K");
  regTl(kTimelineEasyEase, "Easy Ease Keyframes", "F9");
  regTl(kTimelineEasyEaseIn, "Easy Ease In", "Shift+F9");
  regTl(kTimelineEasyEaseOut, "Easy Ease Out", "Ctrl+Shift+F9");
  regTl(kTimelineSetWorkAreaStart, "Set Work Area Start", "B");
  regTl(kTimelineSetWorkAreaEnd, "Set Work Area End", "N");
  regTl(kTimelineAddMarker, "Add Timeline Marker", "*");
  regTl(kTimelineTrimIn, "Trim Layer In-Point", "Alt+[");
  regTl(kTimelineTrimOut, "Trim Layer Out-Point", "Alt+]");
  regTl(kTimelineAlignIn, "Align Layer In-Point", "[");
  regTl(kTimelineAlignOut, "Align Layer Out-Point", "]");
  commands_.registerCommand({std::string(kTimelineTogglePlay), "Play / Pause", "Playback", "Space", nullptr,
                             [this]() { actionTogglePlayPause(); }});
  commands_.registerCommand({"playback.stop", "Stop", "Playback", "", nullptr,
                             [this]() { actionStop(); }});
  commands_.registerCommand({std::string(kTimelineStepPrevFrame), "Step Back 1 Frame", "Playback", "Left", nullptr,
                             [this]() { actionStepFrames(-1); }});
  commands_.registerCommand({std::string(kTimelineStepNextFrame), "Step Forward 1 Frame", "Playback", "Right", nullptr,
                             [this]() { actionStepFrames(1); }});
  commands_.registerCommand({std::string(kViewToggleDocs), "Toggle Documentation", "View", "F1", nullptr,
                             [this]() {
                               if (dockManager_) {
                                 const bool vis = dockManager_->isPanelVisible(QStringLiteral("docs"));
                                 dockManager_->showPanel(QStringLiteral("docs"), !vis);
                               }
                             }});
  commands_.registerCommand({"view.commandPalette", "Command Palette...", "View", "Ctrl+K", nullptr,
                             [this]() { actionOpenCommandPalette(); }});
}

void StudioMainWindow::setupUi() {
  viewport_ = new ViewportGLWidget(this);
  dockManager_ = new WorkspaceDockManager(this, this);
  dockManager_->setCentralWidget(viewport_, QStringLiteral("Viewport"));

  // Left dock: Project / Hierarchy panel
  hierarchyPanel_ = new HierarchyPanel(&document_.project(), &selection_, &clipboard_, &sysClipboard_, this);
  connect(hierarchyPanel_, &HierarchyPanel::selectionChanged, this, [this]() {
    if (!viewportTarget_.viewportCompLocked &&
        selection_.primaryCompIdx >= 0 &&
        selection_.primaryCompIdx < static_cast<int>(document_.project().compositions.size())) {
      viewportTarget_.viewportCompId =
          document_.project().compositions[static_cast<size_t>(selection_.primaryCompIdx)].id;
    }
    refreshInspectorSummary();
    refreshCompositionViews(false);
  });
  connect(hierarchyPanel_, &HierarchyPanel::documentMutated, this,
          [this](const QString& undoLabel, bool invalidateAssets, bool resetSim) {
            if (invalidateAssets) renderHost_.invalidateLocalAssets();
            if (resetSim) renderHost_.resetSimulation();
            document_.commitSnapshot(undoLabel.toStdString());
            refreshCompositionViews();
            refreshInspectorSummary();
            refreshCommandStates();
          });
  connect(hierarchyPanel_, &HierarchyPanel::statusMessage, this, [this](const QString& msg) {
    statusBar()->showMessage(msg, 3000);
  });
  connect(hierarchyPanel_, &HierarchyPanel::requestEditCommand, this, [this](const QString& cmdId) {
    commands_.execute(cmdId.toStdString());
  });
  dockManager_->registerPanel(QStringLiteral("project"), QStringLiteral("Project"),
                              hierarchyPanel_, Qt::LeftDockWidgetArea, true);

  // Left dock (tabified): Asset Browser
  assetBrowserPanel_ = new AssetBrowserPanel(&document_.project(), &selection_, this);
  connect(assetBrowserPanel_, &AssetBrowserPanel::assetsChanged, this,
          [this](const QString& undoLabel, bool invalidateAssets) {
            if (invalidateAssets) renderHost_.invalidateLocalAssets();
            document_.commitSnapshot(undoLabel.toStdString());
            refreshInspectorSummary();
            refreshCommandStates();
          });
  connect(assetBrowserPanel_, &AssetBrowserPanel::statusMessage, this, [this](const QString& msg) {
    statusBar()->showMessage(msg, 3000);
  });
  dockManager_->registerPanel(QStringLiteral("assets"), QStringLiteral("Assets"),
                              assetBrowserPanel_, Qt::LeftDockWidgetArea, true);
  dockManager_->tabifyPanels(QStringLiteral("project"), QStringLiteral("assets"));

  // Right dock: Schema-driven Property Inspector
  inspectorPanel_ = new PropertyInspectorWidget(&document_.project(), &selection_, this);
  connect(inspectorPanel_, &PropertyInspectorWidget::propertyModified, this,
          [this](bool liveOnly, const QString& undoLabel, bool invalidateAssets, bool resetSim) {
            if (invalidateAssets) renderHost_.invalidateLocalAssets();
            if (resetSim) renderHost_.resetSimulation();
            if (!liveOnly) {
              document_.commitSnapshot(undoLabel.toStdString());
              refreshCompositionViews(true);
              refreshCommandStates();
            } else {
              document_.setDirty(true);
            }
          });
  connect(inspectorPanel_, &PropertyInspectorWidget::requestOpenSoundKeys, this, [this]() {
    if (dockManager_) dockManager_->showPanel(QStringLiteral("soundkeys"), true);
  });
  dockManager_->registerPanel(QStringLiteral("inspector"), QStringLiteral("Inspector"),
                              inspectorPanel_, Qt::RightDockWidgetArea, true);

  // Right dock (tabified): SoundKeys panel
  soundKeysPanel_ = new SoundKeysWidget(&document_.project(), &selection_, this);
  connect(soundKeysPanel_, &SoundKeysWidget::soundKeysModified, this,
          [this](bool liveOnly, const QString& undoLabel) {
            if (!liveOnly) {
              document_.commitSnapshot(undoLabel.toStdString());
              refreshCommandStates();
            } else {
              document_.setDirty(true);
            }
          });
  connect(soundKeysPanel_, &SoundKeysWidget::requestAddSoundKeysLayer, this, [this]() {
    if (hierarchyPanel_) {
      hierarchyPanel_->actionAddLayer(iota::model::ElementType::SoundKeys);
      soundKeysPanel_->refreshFromProject();
    }
  });
  dockManager_->registerPanel(QStringLiteral("soundkeys"), QStringLiteral("SoundKeys"),
                              soundKeysPanel_, Qt::RightDockWidgetArea, true);
  dockManager_->tabifyPanels(QStringLiteral("inspector"), QStringLiteral("soundkeys"));

  // Right dock (tabified): GLSL Shader Editor
  shaderEditorPanel_ = new ShaderEditorWidget(&document_.project(), this);
  connect(shaderEditorPanel_, &ShaderEditorWidget::shaderSaved, this, [this](const QString& name) {
    renderHost_.invalidateLocalAssets();
    document_.commitSnapshot(std::string("Edit Shader ") + name.toStdString());
    refreshCommandStates();
  });
  connect(shaderEditorPanel_, &ShaderEditorWidget::statusMessage, this, [this](const QString& msg) {
    statusBar()->showMessage(msg, 3000);
  });
  dockManager_->registerPanel(QStringLiteral("shader_editor"), QStringLiteral("Shader Editor"),
                              shaderEditorPanel_, Qt::RightDockWidgetArea, true);
  dockManager_->tabifyPanels(QStringLiteral("soundkeys"), QStringLiteral("shader_editor"));

  // Right dock (tabified): Lua Script Editor
  scriptEditorPanel_ = new ScriptEditorWidget(&document_.project(), &audio_, &selection_, this);
  connect(scriptEditorPanel_, &ScriptEditorWidget::projectMutated, this, [this](const QString& label) {
    document_.commitSnapshot(label.toStdString());
    refreshCompositionViews();
    refreshInspectorSummary();
    refreshCommandStates();
  });
  connect(scriptEditorPanel_, &ScriptEditorWidget::liveScriptChanged, this, [this]() {
    document_.setDirty(true);
  });
  connect(scriptEditorPanel_, &ScriptEditorWidget::statusMessage, this, [this](const QString& msg) {
    statusBar()->showMessage(msg, 3000);
  });
  dockManager_->registerPanel(QStringLiteral("script_editor"), QStringLiteral("Script Editor"),
                              scriptEditorPanel_, Qt::RightDockWidgetArea, true);
  dockManager_->tabifyPanels(QStringLiteral("shader_editor"), QStringLiteral("script_editor"));

  // Right dock (tabified): Built-in Documentation
  docsPanel_ = new DocsWidget(this);
  dockManager_->registerPanel(QStringLiteral("docs"), QStringLiteral("Documentation"),
                              docsPanel_, Qt::RightDockWidgetArea, false);
  dockManager_->tabifyPanels(QStringLiteral("script_editor"), QStringLiteral("docs"));

  // Bottom dock: Full custom QPainter Timeline panel
  timelinePanel_ = new TimelineWidget(&document_.project(), &audio_, &selection_,
                                      &keySelection_, &clipboard_, this);
  connect(timelinePanel_, &TimelineWidget::seekRequested, this, [this](double sec) {
    transport_.seekSeconds(audio_, sec);
    updateTimecodeAndHud();
  });
  connect(timelinePanel_, &TimelineWidget::activeCompositionChanged, this, [this](int idx) {
    if (!viewportTarget_.viewportCompLocked &&
        idx >= 0 && idx < static_cast<int>(document_.project().compositions.size())) {
      viewportTarget_.viewportCompId = document_.project().compositions[static_cast<size_t>(idx)].id;
    }
    refreshInspectorSummary();
    refreshCompositionViews(true);
  });
  connect(timelinePanel_, &TimelineWidget::selectionChanged, this, [this]() {
    if (hierarchyPanel_) hierarchyPanel_->syncSelectionFromModel();
    refreshInspectorSummary();
  });
  connect(timelinePanel_, &TimelineWidget::timelineMutated, this,
          [this](bool liveOnly, const QString& undoLabel, bool resetSim) {
            if (resetSim) renderHost_.resetSimulation();
            if (!liveOnly) {
              document_.commitSnapshot(undoLabel.toStdString());
              refreshCommandStates();
            } else {
              document_.setDirty(true);
            }
          });
  connect(timelinePanel_, &TimelineWidget::requestCommand, this, [this](const QString& cmdId) {
    commands_.execute(cmdId.toStdString());
  });
  connect(timelinePanel_, &TimelineWidget::statusMessage, this, [this](const QString& msg) {
    statusBar()->showMessage(msg, 3000);
  });
  dockManager_->registerPanel(QStringLiteral("timeline"), QStringLiteral("Timeline"),
                              timelinePanel_, Qt::BottomDockWidgetArea, true);

  // Bottom dock (tabified): Value/Speed Bezier Graph Editor
  graphEditorPanel_ = new GraphEditorWidget(&document_.project(), &selection_, &keySelection_, this);
  connect(graphEditorPanel_, &GraphEditorWidget::seekRequested, this, [this](double sec) {
    transport_.seekSeconds(audio_, sec);
    updateTimecodeAndHud();
  });
  connect(graphEditorPanel_, &GraphEditorWidget::selectionChanged, this, [this]() {
    if (timelinePanel_) timelinePanel_->refreshFromProject();
  });
  connect(graphEditorPanel_, &GraphEditorWidget::graphMutated, this,
          [this](bool liveOnly, const QString& undoLabel) {
            if (!liveOnly) {
              document_.commitSnapshot(undoLabel.toStdString());
              refreshCommandStates();
            } else {
              document_.setDirty(true);
            }
            if (timelinePanel_) timelinePanel_->refreshFromProject();
          });
  connect(graphEditorPanel_, &GraphEditorWidget::statusMessage, this, [this](const QString& msg) {
    statusBar()->showMessage(msg, 3000);
  });
  dockManager_->registerPanel(QStringLiteral("graph_editor"), QStringLiteral("Graph Editor"),
                              graphEditorPanel_, Qt::BottomDockWidgetArea, true);
  dockManager_->tabifyPanels(QStringLiteral("timeline"), QStringLiteral("graph_editor"));

  dockManager_->resetDefaultLayout();

  statusStatsLabel_ = new QLabel(this);
  statusBar()->addPermanentWidget(statusStatsLabel_);

#ifdef IOTA_ENABLE_VIDEO_EXPORT
  exportProgressBar_ = new QProgressBar(this);
  exportProgressBar_->setMaximumWidth(180);
  exportProgressBar_->setVisible(false);
  exportCancelBtn_ = new QPushButton(QStringLiteral("Cancel Export"), this);
  exportCancelBtn_->setVisible(false);
  connect(exportCancelBtn_, &QPushButton::clicked, this, [this]() {
    exportRunner_.cancel();
  });
  statusBar()->addPermanentWidget(exportProgressBar_);
  statusBar()->addPermanentWidget(exportCancelBtn_);

  connect(&exportRunner_, &ExportRenderRunner::progressChanged, this,
          [this](int enc, int total, const QString& encName) {
            if (exportProgressBar_) {
              exportProgressBar_->setVisible(true);
              exportProgressBar_->setRange(0, std::max(1, total));
              exportProgressBar_->setValue(enc);
              exportProgressBar_->setFormat(QStringLiteral("%p% (%1/%2) %3").arg(enc).arg(total).arg(encName));
            }
            if (exportCancelBtn_) exportCancelBtn_->setVisible(true);
          });
  connect(&exportRunner_, &ExportRenderRunner::finished, this,
          [this](bool ok, const QString& msg, const QString& outPath) {
            if (exportProgressBar_) exportProgressBar_->setVisible(false);
            if (exportCancelBtn_) exportCancelBtn_->setVisible(false);
            statusBar()->showMessage(msg, 6000);
            if (!ok && msg != QStringLiteral("Export cancelled.")) {
              QMessageBox::warning(this, QStringLiteral("Export Failed"), msg);
            } else if (ok) {
              statusBar()->showMessage(msg + QStringLiteral(" -> ") + outPath, 8000);
            }
          });
#endif
}

void StudioMainWindow::setupMenusAndToolbar() {
  using namespace iota::editor_core::cmd;

  auto* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
  auto* actNew = fileMenu->addAction(makeTintedIcon(theme_, IconId::New), QStringLiteral("&New Project"));
  actNew->setShortcut(QKeySequence::New);
  commandActions_[std::string(kFileNew)] = actNew;
  connect(actNew, &QAction::triggered, this, [this]() { commands_.execute(kFileNew); });

  auto* actOpen = fileMenu->addAction(makeTintedIcon(theme_, IconId::Open), QStringLiteral("&Open Project..."));
  actOpen->setShortcut(QKeySequence::Open);
  commandActions_[std::string(kFileOpen)] = actOpen;
  connect(actOpen, &QAction::triggered, this, [this]() { commands_.execute(kFileOpen); });

  auto* actProjMgr = fileMenu->addAction(QStringLiteral("Project &Manager..."));
  connect(actProjMgr, &QAction::triggered, this, [this]() { actionOpenProjectManager(); });

  auto* actOpenAudio = fileMenu->addAction(QStringLiteral("Open &Audio..."));
  connect(actOpenAudio, &QAction::triggered, this, [this]() { actionOpenAudio(); });

  auto* actTone = fileMenu->addAction(QStringLiteral("Load 110 Hz Synth &Test Tone"));
  connect(actTone, &QAction::triggered, this, [this]() { actionLoadTestTone(); });

  fileMenu->addSeparator();
  actSave_ = fileMenu->addAction(makeTintedIcon(theme_, IconId::Save), QStringLiteral("&Save Project"));
  actSave_->setShortcut(QKeySequence::Save);
  commandActions_[std::string(kFileSave)] = actSave_;
  connect(actSave_, &QAction::triggered, this, [this]() { commands_.execute(kFileSave); });

  auto* actSaveAs = fileMenu->addAction(QStringLiteral("Save Project &As..."));
  actSaveAs->setShortcut(QKeySequence::SaveAs);
  commandActions_[std::string(kFileSaveAs)] = actSaveAs;
  connect(actSaveAs, &QAction::triggered, this, [this]() { commands_.execute(kFileSaveAs); });

#ifdef IOTA_ENABLE_VIDEO_EXPORT
  auto* actExport = fileMenu->addAction(QStringLiteral("&Export Video..."));
  actExport->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
  connect(actExport, &QAction::triggered, this, [this]() { actionExportVideo(); });
#endif

  fileMenu->addSeparator();
  auto* actQuit = fileMenu->addAction(QStringLiteral("&Quit"));
  actQuit->setShortcut(QKeySequence::Quit);
  connect(actQuit, &QAction::triggered, this, &QWidget::close);

  auto* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
  actUndo_ = editMenu->addAction(makeTintedIcon(theme_, IconId::Undo), QStringLiteral("&Undo"));
  actUndo_->setShortcut(QKeySequence::Undo);
  commandActions_[std::string(kEditUndo)] = actUndo_;
  connect(actUndo_, &QAction::triggered, this, [this]() { commands_.execute(kEditUndo); });

  actRedo_ = editMenu->addAction(makeTintedIcon(theme_, IconId::Redo), QStringLiteral("&Redo"));
  actRedo_->setShortcut(QKeySequence::Redo);
  commandActions_[std::string(kEditRedo)] = actRedo_;
  connect(actRedo_, &QAction::triggered, this, [this]() { commands_.execute(kEditRedo); });

  editMenu->addSeparator();
  auto addEditAct = [&](const char* label, std::string_view cmdId, const QKeySequence& seq) {
    auto* a = editMenu->addAction(QString::fromUtf8(label));
    if (!seq.isEmpty()) a->setShortcut(seq);
    commandActions_[std::string(cmdId)] = a;
    connect(a, &QAction::triggered, this, [this, cmdId]() { commands_.execute(cmdId); });
  };
  addEditAct("Cu&t", kEditCut, QKeySequence::Cut);
  addEditAct("&Copy", kEditCopy, QKeySequence::Copy);
  addEditAct("&Paste", kEditPaste, QKeySequence::Paste);
  addEditAct("&Duplicate", kEditDuplicate, QKeySequence(QStringLiteral("Ctrl+D")));
  addEditAct("&Delete", kEditDelete, QKeySequence::Delete);
  editMenu->addSeparator();
  addEditAct("Pre-&Compose", kEditPrecompose, QKeySequence(QStringLiteral("Ctrl+Shift+C")));
  addEditAct("Move Layer &Up", kEditNudgeUp, QKeySequence(QStringLiteral("Ctrl+Alt+Up")));
  addEditAct("Move Layer Do&wn", kEditNudgeDown, QKeySequence(QStringLiteral("Ctrl+Alt+Down")));

  editMenu->addSeparator();
  auto* actResetSim = editMenu->addAction(makeTintedIcon(theme_, IconId::ResetSim),
                                          QStringLiteral("Reset &Simulation"));
  connect(actResetSim, &QAction::triggered, this, [this]() { actionResetSimulation(); });

  auto* actPrefs = editMenu->addAction(QStringLiteral("&Preferences..."));
  actPrefs->setShortcut(QKeySequence::Preferences);
  connect(actPrefs, &QAction::triggered, this, [this]() { actionOpenPreferences(); });

  auto* playMenu = menuBar()->addMenu(QStringLiteral("&Playback"));
  actPlayPause_ = playMenu->addAction(makeTintedIcon(theme_, IconId::Play), QStringLiteral("&Play / Pause"));
  actPlayPause_->setShortcut(Qt::Key_Space);
  commandActions_[std::string(kTimelineTogglePlay)] = actPlayPause_;
  connect(actPlayPause_, &QAction::triggered, this, [this]() { commands_.execute(kTimelineTogglePlay); });

  auto* actStop = playMenu->addAction(makeTintedIcon(theme_, IconId::Stop), QStringLiteral("&Stop"));
  commandActions_["playback.stop"] = actStop;
  connect(actStop, &QAction::triggered, this, [this]() { commands_.execute("playback.stop"); });

  auto* actStepBack = playMenu->addAction(makeTintedIcon(theme_, IconId::StepBack),
                                          QStringLiteral("Step &Back 1 Frame"));
  commandActions_[std::string(kTimelineStepPrevFrame)] = actStepBack;
  connect(actStepBack, &QAction::triggered, this, [this]() { commands_.execute(kTimelineStepPrevFrame); });

  auto* actStepFwd = playMenu->addAction(makeTintedIcon(theme_, IconId::StepForward),
                                         QStringLiteral("Step &Forward 1 Frame"));
  commandActions_[std::string(kTimelineStepNextFrame)] = actStepFwd;
  connect(actStepFwd, &QAction::triggered, this, [this]() { commands_.execute(kTimelineStepNextFrame); });

  playMenu->addSeparator();
  auto addTlAct = [&](const char* label, std::string_view id, const QKeySequence& seq) {
    auto* a = playMenu->addAction(QString::fromUtf8(label));
    if (!seq.isEmpty()) a->setShortcut(seq);
    commandActions_[std::string(id)] = a;
    connect(a, &QAction::triggered, this, [this, id]() { commands_.execute(id); });
  };
  addTlAct("Step Back 10 Frames", kTimelineStepPrev10Frames, QKeySequence(QStringLiteral("Shift+Left")));
  addTlAct("Step Forward 10 Frames", kTimelineStepNext10Frames, QKeySequence(QStringLiteral("Shift+Right")));
  addTlAct("Previous Keyframe", kTimelineJumpPrevKey, QKeySequence(QStringLiteral("J")));
  addTlAct("Next Keyframe", kTimelineJumpNextKey, QKeySequence(QStringLiteral("K")));
  playMenu->addSeparator();
  addTlAct("Easy Ease", kTimelineEasyEase, QKeySequence(QStringLiteral("F9")));
  addTlAct("Set Work Area Start", kTimelineSetWorkAreaStart, QKeySequence(QStringLiteral("B")));
  addTlAct("Set Work Area End", kTimelineSetWorkAreaEnd, QKeySequence(QStringLiteral("N")));
  addTlAct("Add Marker", kTimelineAddMarker, QKeySequence(QStringLiteral("*")));
  addTlAct("Split Layer", kEditSplitLayer, QKeySequence(QStringLiteral("Ctrl+Shift+D")));

  auto* viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
  auto* appearanceMenu = viewMenu->addMenu(makeTintedIcon(theme_, IconId::Theme), QStringLiteral("&Appearance"));
  auto* schemeGroup = new QActionGroup(this);
  auto addSchemeAct = [&](const QString& label, ColorSchemeMode mode) {
    auto* a = appearanceMenu->addAction(label);
    a->setCheckable(true);
    a->setChecked(theme_.colorSchemeMode() == mode);
    schemeGroup->addAction(a);
    connect(a, &QAction::triggered, this, [this, mode]() { theme_.setColorSchemeMode(mode); });
  };
  addSchemeAct(QStringLiteral("Follow System"), ColorSchemeMode::FollowSystem);
  addSchemeAct(QStringLiteral("Iota Dark"), ColorSchemeMode::IotaDark);
  addSchemeAct(QStringLiteral("Iota Light"), ColorSchemeMode::IotaLight);

  auto* styleMenu = viewMenu->addMenu(QStringLiteral("&Widget Style"));
  auto* styleGroup = new QActionGroup(this);
  auto addStyleAct = [&](const QString& label, WidgetStyleMode mode) {
    auto* a = styleMenu->addAction(label);
    a->setCheckable(true);
    a->setChecked(theme_.widgetStyleMode() == mode);
    styleGroup->addAction(a);
    connect(a, &QAction::triggered, this, [this, mode]() { theme_.setWidgetStyleMode(mode); });
  };
  addStyleAct(QStringLiteral("System Native"), WidgetStyleMode::System);
  addStyleAct(QStringLiteral("Fusion"), WidgetStyleMode::Fusion);

  viewMenu->addSeparator();
  auto* panelsMenu = viewMenu->addMenu(QStringLiteral("&Panels"));
  for (const auto& id : dockManager_->panelIds()) {
    if (auto* a = dockManager_->toggleViewAction(id)) {
      panelsMenu->addAction(a);
    }
  }

  viewMenu->addSeparator();
  auto* actSecondaryVp = viewMenu->addAction(makeTintedIcon(theme_, IconId::Viewport),
                                             QStringLiteral("Open Secondary &Viewport Window"));
  connect(actSecondaryVp, &QAction::triggered, this, [this]() { openSecondaryViewport(); });

  actShowHud_ = viewMenu->addAction(QStringLiteral("Show Viewport &HUD"));
  actShowHud_->setCheckable(true);
  actShowHud_->setChecked(true);
  connect(actShowHud_, &QAction::toggled, this, [this](bool checked) {
    viewport_->setHudVisible(checked);
  });

  auto* actPalette = viewMenu->addAction(QStringLiteral("&Command Palette..."));
  actPalette->setShortcut(QKeySequence(QStringLiteral("Ctrl+K")));
  commandActions_["view.commandPalette"] = actPalette;
  connect(actPalette, &QAction::triggered, this, [this]() { commands_.execute("view.commandPalette"); });

  workspacesMenu_ = viewMenu->addMenu(makeTintedIcon(theme_, IconId::Layout), QStringLiteral("&Workspaces"));
  rebuildWorkspacesMenu(workspacesMenu_);

  auto* actResetLayout = viewMenu->addAction(QStringLiteral("&Reset Workspace Layout"));
  connect(actResetLayout, &QAction::triggered, this, [this]() {
    dockManager_->resetDefaultLayout();
  });

  auto* helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));
  auto* actDocs = helpMenu->addAction(QStringLiteral("&Documentation"));
  actDocs->setShortcut(QKeySequence(QStringLiteral("F1")));
  commandActions_[std::string(kViewToggleDocs)] = actDocs;
  connect(actDocs, &QAction::triggered, this, [this]() { commands_.execute(kViewToggleDocs); });
  auto* actAbout = helpMenu->addAction(QStringLiteral("&About Iota Studio"));
  connect(actAbout, &QAction::triggered, this, [this]() { showAboutDialog(); });

#ifdef IOTA_ENABLE_MCP
  auto* mcpMenu = menuBar()->addMenu(QStringLiteral("&MCP"));
  actMcpToggle_ = mcpMenu->addAction(QStringLiteral("Enable &Live Bridge"));
  actMcpToggle_->setCheckable(true);
  connect(actMcpToggle_, &QAction::triggered, this, [this](bool enable) {
    if (enable) {
      if (!enableMcpLiveBridge()) {
        actMcpToggle_->setChecked(false);
      }
    } else {
      disableMcpLiveBridge(QStringLiteral("MCP Live Bridge disabled"));
    }
  });
#endif

  // Main toolbar
  auto* tb = addToolBar(QStringLiteral("Main Toolbar"));
  tb->setObjectName(QStringLiteral("main_toolbar"));
  tb->setMovable(false);
  tb->setIconSize(QSize(18, 18));

  tb->addAction(actNew);
  tb->addAction(actOpen);
  tb->addAction(actSave_);
  tb->addSeparator();
  tb->addAction(actUndo_);
  tb->addAction(actRedo_);
  tb->addSeparator();
  tb->addAction(actStepBack);
  tb->addAction(actPlayPause_);
  tb->addAction(actStop);
  tb->addAction(actStepFwd);

  timecodeLabel_ = new QLabel(QStringLiteral("  00:00:00  "), tb);
  QFont mono = timecodeLabel_->font();
  mono.setStyleHint(QFont::Monospace);
  mono.setBold(true);
  timecodeLabel_->setFont(mono);
  tb->addWidget(timecodeLabel_);

  tb->addSeparator();
  compCombo_ = new QComboBox(tb);
  compCombo_->setMinimumWidth(160);
  connect(compCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
    if (updatingUi_ || idx < 0) return;
    const auto& comps = document_.project().compositions;
    if (idx < static_cast<int>(comps.size())) {
      viewportTarget_.viewportCompId = comps[static_cast<size_t>(idx)].id;
      if (!viewportTarget_.viewportCompLocked) {
        selection_.selectComposition(idx);
      }
      refreshInspectorSummary();
    }
  });
  tb->addWidget(compCombo_);

  lockPinBtn_ = new QToolButton(tb);
  lockPinBtn_->setCheckable(true);
  lockPinBtn_->setToolTip(QStringLiteral("Pin Viewport to Selected Composition"));
  lockPinBtn_->setIcon(makeTintedIcon(theme_, IconId::Unlock));
  connect(lockPinBtn_, &QToolButton::toggled, this, [this](bool locked) {
    viewportTarget_.viewportCompLocked = locked;
    lockPinBtn_->setIcon(makeTintedIcon(theme_, locked ? IconId::Lock : IconId::Unlock));
    refreshInspectorSummary();
  });
  tb->addWidget(lockPinBtn_);

  tb->addSeparator();
  resCombo_ = new QComboBox(tb);
  for (const auto& preset : kResPresets) {
    resCombo_->addItem(QString::fromUtf8(preset.label));
  }
  resCombo_->setCurrentIndex(0);
  connect(resCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
    if (idx < 0 || idx >= static_cast<int>(std::size(kResPresets))) return;
    previewWidth_ = kResPresets[idx].width;
    previewHeight_ = kResPresets[idx].height;
    document_.project().metadata.previewWidth = previewWidth_;
    document_.project().metadata.previewHeight = previewHeight_;
    refreshInspectorSummary();
  });
  tb->addWidget(resCombo_);
}

void StudioMainWindow::setupRenderLoop() {
  frameClock_.start();
  lastTickNs_ = frameClock_.nsecsElapsed();
  lastLabelUpdateNs_ = lastTickNs_;

  renderTimer_.setInterval(16);
  connect(&renderTimer_, &QTimer::timeout, this, &StudioMainWindow::onRenderTick);
  renderTimer_.start();
}

void StudioMainWindow::applyThemeTokens(const EditorSurfaceTokens& tokens) {
  if (dockManager_) {
    dockManager_->setSurfaceTokens(tokens);
  }
  if (viewport_) {
    viewport_->setSurfaceTokens(tokens);
  }
  for (auto& win : secondaryViewports_) {
    if (win) {
      if (auto* vp = win->findChild<ViewportGLWidget*>()) {
        vp->setSurfaceTokens(tokens);
      }
    }
  }
  if (timelinePanel_) {
    timelinePanel_->setSurfaceTokens(tokens);
  }
  if (graphEditorPanel_) {
    graphEditorPanel_->setSurfaceTokens(tokens);
  }
  if (inspectorPanel_) {
    inspectorPanel_->setSurfaceTokens(tokens);
  }
  if (soundKeysPanel_) {
    soundKeysPanel_->setSurfaceTokens(tokens);
  }
  if (shaderEditorPanel_) {
    shaderEditorPanel_->setSurfaceTokens(tokens);
  }
  if (scriptEditorPanel_) {
    scriptEditorPanel_->setSurfaceTokens(tokens);
  }
  if (docsPanel_) {
    docsPanel_->setSurfaceTokens(tokens);
  }
  updatePlayButtonVisual();
  if (lockPinBtn_) {
    lockPinBtn_->setIcon(makeTintedIcon(theme_, viewportTarget_.viewportCompLocked ? IconId::Lock : IconId::Unlock));
  }
}

void StudioMainWindow::loadStarterProject() {
  document_.resetProject(iota::model::createStarterProject(), {}, false);
  audio_.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 8.0, 44100, 0.35f, "110 Hz Synth Test Tone"));
  transport_.resetPlayAccum(0.0);
  selection_.selectComposition(0);
  if (!document_.project().compositions.empty()) {
    viewportTarget_.viewportCompId = document_.project().compositions[0].id;
  }
  refreshCompositionViews();
  refreshInspectorSummary();
  refreshWindowTitle();
  refreshCommandStates();
  statusBar()->showMessage(QStringLiteral("Loaded starter project + 110 Hz test tone"), 4000);
}

bool StudioMainWindow::openProjectFile(const std::filesystem::path& path) {
  std::string err;
  if (!document_.loadFromFile(path, &err)) {
    QMessageBox::warning(this, QStringLiteral("Open Project Failed"), QString::fromStdString(err));
    return false;
  }
  const auto& meta = document_.project().metadata;
  if (meta.previewWidth >= 64 && meta.previewHeight >= 64) {
    previewWidth_ = meta.previewWidth;
    previewHeight_ = meta.previewHeight;
  }
  if (meta.targetFps >= 15 && meta.targetFps <= 120) {
    targetFps_ = meta.targetFps;
  }
  if (!meta.audioPath.empty()) {
    if (auto resolved = iota::preset_io::resolvePortableAudioPath(meta.audioPath, path)) {
      if (audio_.loadFile(*resolved)) {
        transport_.resetPlayAccum(0.0);
        audio_.pause();
      }
    }
  }
  selection_.selectComposition(0);
  viewportTarget_.viewportCompLocked = false;
  if (!document_.project().compositions.empty()) {
    viewportTarget_.viewportCompId = document_.project().compositions[0].id;
  }
  refreshCompositionViews();
  refreshInspectorSummary();
  refreshWindowTitle();
  refreshCommandStates();
  recordProjectInLibrary(path);
  statusBar()->showMessage(QStringLiteral("Opened %1").arg(QString::fromStdString(iota::core::pathFilenameUtf8(path))), 4000);
  return true;
}

void StudioMainWindow::recordProjectInLibrary(const std::filesystem::path& path) {
  if (path.empty()) return;
  iota::preset_io::RecentProjectEntry entry;
  entry.name = document_.project().metadata.name;
  if (entry.name.empty()) entry.name = iota::core::pathStemUtf8(path);
  entry.path = iota::core::pathToUtf8(path);
  entry.compositionCount = static_cast<int>(document_.project().compositions.size());
  entry.assetCount = static_cast<int>(document_.project().localAssets.size());
  projectLibrary_.recordOpened(std::move(entry));
  projectLibrary_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
}

void StudioMainWindow::actionOpenProjectManager() {
  ProjectManagerDialog dlg(projectLibrary_, this);
  if (dlg.exec() != QDialog::Accepted) return;
  if (auto p = dlg.selectedOpenPath()) {
    openProjectFile(*p);
  } else if (auto proj = dlg.createdProject()) {
    document_.resetProject(std::move(*proj), {}, true);
    previewWidth_ = document_.project().metadata.previewWidth;
    previewHeight_ = document_.project().metadata.previewHeight;
    targetFps_ = document_.project().metadata.targetFps;
    selection_.selectComposition(0);
    viewportTarget_.viewportCompLocked = false;
    if (!document_.project().compositions.empty()) {
      viewportTarget_.viewportCompId = document_.project().compositions[0].id;
    }
    refreshCompositionViews();
    refreshInspectorSummary();
    refreshWindowTitle();
    refreshCommandStates();
  }
}

void StudioMainWindow::actionOpenPreferences() {
  PreferencesDialog dlg(theme_, prefs_, &commands_, &shortcutOverrides_, this);
  if (dlg.exec() == QDialog::Accepted) {
    applyShortcutOverrides();
  }
  refreshInspectorSummary();
}

void StudioMainWindow::actionOpenCommandPalette() {
  CommandPaletteDialog dlg(commands_, shortcutOverrides_, this);
  if (dlg.exec() == QDialog::Accepted) {
    const QString id = dlg.selectedCommandId();
    if (!id.isEmpty()) {
      commands_.execute(id.toStdString());
    }
  }
}

void StudioMainWindow::applyShortcutOverrides() {
  for (const auto& cmd : commands_.all()) {
    const auto actIt = commandActions_.find(cmd.id);
    if (actIt == commandActions_.end() || !actIt->second) continue;
    QString seq = QString::fromStdString(cmd.defaultShortcut);
    if (const auto ovIt = shortcutOverrides_.find(cmd.id); ovIt != shortcutOverrides_.end()) {
      seq = ovIt->second;
    }
    actIt->second->setShortcut(QKeySequence(seq));
  }
}

void StudioMainWindow::rebuildWorkspacesMenu(QMenu* menu) {
  if (!menu || !dockManager_) return;
  menu->clear();
  for (const QString& preset : WorkspaceDockManager::builtinWorkspacePresets()) {
    auto* a = menu->addAction(preset);
    connect(a, &QAction::triggered, this, [this, preset]() {
      if (dockManager_) dockManager_->applyWorkspacePreset(preset);
      statusBar()->showMessage(QStringLiteral("Workspace: %1").arg(preset), 2500);
    });
  }
  const QStringList custom = dockManager_->customWorkspaceNames();
  if (!custom.isEmpty()) {
    menu->addSeparator();
    for (const QString& name : custom) {
      auto* a = menu->addAction(name);
      connect(a, &QAction::triggered, this, [this, name]() {
        if (dockManager_) dockManager_->restoreCustomWorkspace(name);
        statusBar()->showMessage(QStringLiteral("Restored workspace: %1").arg(name), 2500);
      });
    }
  }
  menu->addSeparator();
  auto* actSaveWs = menu->addAction(QStringLiteral("Save Current Workspace..."));
  connect(actSaveWs, &QAction::triggered, this, [this]() {
    if (!dockManager_) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Save Workspace"),
                                               QStringLiteral("Workspace name:"),
                                               QLineEdit::Normal, QStringLiteral("Custom"), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    dockManager_->saveCustomWorkspace(name.trimmed());
    rebuildWorkspacesMenu(workspacesMenu_);
    statusBar()->showMessage(QStringLiteral("Saved workspace: %1").arg(name.trimmed()), 3000);
  });
}

void StudioMainWindow::refreshWindowTitle() {
  const auto& raw = document_.project().metadata.name;
  const QString name = raw.empty() ? QStringLiteral("Untitled Project") : QString::fromStdString(raw);
  const QString dirtyMark = document_.isDirty() ? QStringLiteral(" *") : QString{};
  setWindowTitle(QStringLiteral("Iota Studio (Qt 6) — %1%2").arg(name, dirtyMark));
}

void StudioMainWindow::refreshCompositionViews(bool reloadHierarchy) {
  updatingUi_ = true;
  const auto& comps = document_.project().compositions;

  if (reloadHierarchy && hierarchyPanel_) {
    hierarchyPanel_->refreshFromModel(true);
  }
  if (reloadHierarchy && assetBrowserPanel_) {
    assetBrowserPanel_->refreshAssets();
  }

  if (compCombo_) {
    compCombo_->clear();
    for (int i = 0; i < static_cast<int>(comps.size()); ++i) {
      compCombo_->addItem(QString::fromStdString(comps[static_cast<size_t>(i)].displayName));
    }
    const int activeIdx = viewportTarget_.resolveCompositionIndex(document_.project(), selection_.primaryCompIdx);
    if (activeIdx >= 0 && activeIdx < compCombo_->count()) {
      compCombo_->setCurrentIndex(activeIdx);
    }
  }

  if (timelinePanel_) {
    timelinePanel_->refreshFromProject();
  }
  if (graphEditorPanel_) {
    graphEditorPanel_->refreshFromProject();
  }
  updatingUi_ = false;
}

void StudioMainWindow::refreshInspectorSummary() {
  if (!inspectorPanel_) return;
  const auto& proj = document_.project();
  const int activeIdx = viewportTarget_.resolveCompositionIndex(proj, selection_.primaryCompIdx);
  QString compName = QStringLiteral("(none)");
  size_t elemCount = 0;
  if (activeIdx >= 0 && activeIdx < static_cast<int>(proj.compositions.size())) {
    const auto& c = proj.compositions[static_cast<size_t>(activeIdx)];
    compName = QString::fromStdString(c.displayName);
    elemCount = c.elements.size();
  }

  const QString schemeName =
      theme_.colorSchemeMode() == ColorSchemeMode::FollowSystem
          ? QStringLiteral("Follow System")
          : (theme_.colorSchemeMode() == ColorSchemeMode::IotaDark ? QStringLiteral("Iota Dark")
                                                                   : QStringLiteral("Iota Light"));
  const QString styleNote =
      theme_.usingFallbackStyle()
          ? QStringLiteral("%1 (fallback from %2)").arg(theme_.activeStyleName(), theme_.nativeStyleName())
          : QStringLiteral("%1 (native: %2)").arg(theme_.activeStyleName(), theme_.nativeStyleName());

  inspectorPanel_->setDiagnosticsText(
      QStringLiteral(
          "<b>Composition:</b> %1 (%2 layers)%3<br>"
          "<b>Resolution:</b> %4×%5 @ %6 fps<br>"
          "<b>Color Scheme:</b> %7 (%8)<br>"
          "<b>Widget Style:</b> %9<br>"
          "<b>GPU:</b> %10<br>"
          "<b>OpenGL:</b> %11")
          .arg(compName)
          .arg(elemCount)
          .arg(viewportTarget_.viewportCompLocked ? QStringLiteral(" [Pinned]") : QString{})
          .arg(previewWidth_)
          .arg(previewHeight_)
          .arg(targetFps_)
          .arg(schemeName, theme_.isDark() ? QStringLiteral("Dark") : QStringLiteral("Light"))
          .arg(styleNote)
          .arg(renderHost_.gpuDeviceName())
          .arg(renderHost_.glVersionString()));
  inspectorPanel_->rebuild();
  if (soundKeysPanel_) {
    soundKeysPanel_->refreshFromProject();
  }
  if (shaderEditorPanel_) {
    shaderEditorPanel_->refreshShaderList();
  }
  if (scriptEditorPanel_) {
    scriptEditorPanel_->refreshFromProject();
  }
}

void StudioMainWindow::refreshCommandStates() {
  if (actUndo_) actUndo_->setEnabled(document_.undoStack().canUndo());
  if (actRedo_) actRedo_->setEnabled(document_.undoStack().canRedo());
}

void StudioMainWindow::updatePlayButtonVisual() {
  if (!actPlayPause_) return;
  const bool playing = audio_.isPlaying();
  actPlayPause_->setIcon(makeTintedIcon(theme_, playing ? IconId::Pause : IconId::Play));
  actPlayPause_->setText(playing ? QStringLiteral("&Pause") : QStringLiteral("&Play"));
}

void StudioMainWindow::updateTimecodeAndHud() {
  const double curSec = audio_.currentTimeSeconds();
  if (inspectorPanel_) {
    inspectorPanel_->setCurrentLocalTime(curSec, targetFps_);
  }
  if (timecodeLabel_) {
    const std::string tc = iota::editor_core::TransportController::formatTimecode(
        curSec, targetFps_, iota::editor_core::TimecodeFormat::Smpte);
    timecodeLabel_->setText(QStringLiteral("  %1  ").arg(QString::fromStdString(tc)));
  }

  if (timelinePanel_) {
    timelinePanel_->setPlaybackState(curSec, targetFps_);
  }
  if (graphEditorPanel_) {
    graphEditorPanel_->setPlaybackState(curSec, targetFps_);
  }

  const auto& st = renderHost_.lastStats();
  const QString hud = QStringLiteral("%1×%2 | %3 | Draws: %4 | %5")
                          .arg(previewWidth_)
                          .arg(previewHeight_)
                          .arg(st.hdrPipelineActive ? QStringLiteral("HDR16F") : QStringLiteral("SDR8"))
                          .arg(st.drawCalls)
                          .arg(st.bloomActive ? QStringLiteral("Bloom ON") : QStringLiteral("Bloom OFF"));
  if (viewport_) {
    viewport_->setHudOverlayText(hud);
  }
  if (statusStatsLabel_) {
    statusStatsLabel_->setText(QStringLiteral(" %1  |  Frames: %2  |  Style: %3 ")
                                   .arg(hud)
                                   .arg(renderHost_.frameCount())
                                   .arg(theme_.activeStyleName()));
  }
}

void StudioMainWindow::actionNewProject() {
  loadStarterProject();
}

void StudioMainWindow::actionOpenProject() {
  const QString chosen = QFileDialog::getOpenFileName(
      this, QStringLiteral("Open Iota Project"), QString(),
      QStringLiteral("Iota Projects (*.iota *.viz *.json);;All Files (*)"));
  if (!chosen.isEmpty()) {
    openProjectFile(iota::core::pathFromUtf8(chosen.toStdString()));
  }
}

void StudioMainWindow::actionOpenAudio() {
  const QString chosen = QFileDialog::getOpenFileName(
      this, QStringLiteral("Open Audio Track"), QString(),
      QStringLiteral("Audio Files (*.mp3 *.wav *.flac *.ogg *.m4a);;All Files (*)"));
  if (chosen.isEmpty()) return;
  std::string err;
  if (audio_.loadFile(iota::core::pathFromUtf8(chosen.toStdString()), &err)) {
    document_.project().metadata.audioPath = chosen.toStdString();
    transport_.resetPlayAccum(0.0);
    updateTimecodeAndHud();
    statusBar()->showMessage(QStringLiteral("Loaded audio: %1").arg(QFileInfo(chosen).fileName()), 4000);
  } else {
    QMessageBox::warning(this, QStringLiteral("Audio Load Failed"), QString::fromStdString(err));
  }
}

void StudioMainWindow::actionLoadTestTone() {
  audio_.loadTrack(iota::audio::createSyntheticSineTrack(110.0f, 8.0, 44100, 0.35f, "110 Hz Synth Test Tone"));
  transport_.resetPlayAccum(0.0);
  updateTimecodeAndHud();
  statusBar()->showMessage(QStringLiteral("Loaded 110 Hz synth test tone"), 3000);
}

void StudioMainWindow::actionSaveProject() {
  if (document_.currentPath().empty()) {
    actionSaveProjectAs();
    return;
  }
  std::string err;
  if (!document_.saveToFile(document_.currentPath(), previewWidth_, previewHeight_, targetFps_, &err)) {
    QMessageBox::warning(this, QStringLiteral("Save Failed"), QString::fromStdString(err));
  } else {
    recordProjectInLibrary(document_.currentPath());
    statusBar()->showMessage(QStringLiteral("Saved project"), 3000);
  }
}

void StudioMainWindow::actionSaveProjectAs() {
  const QString chosen = QFileDialog::getSaveFileName(
      this, QStringLiteral("Save Project As"), QStringLiteral("untitled.iota"),
      QStringLiteral("Iota Project (*.iota);;All Files (*)"));
  if (chosen.isEmpty()) return;
  std::string err;
  const auto target = iota::core::pathFromUtf8(chosen.toStdString());
  if (!document_.saveToFile(target, previewWidth_, previewHeight_, targetFps_, &err)) {
    QMessageBox::warning(this, QStringLiteral("Save Failed"), QString::fromStdString(err));
  } else {
    recordProjectInLibrary(target);
    statusBar()->showMessage(QStringLiteral("Saved %1").arg(QFileInfo(chosen).fileName()), 3000);
  }
}

void StudioMainWindow::actionUndo() {
  auto res = document_.undo();
  if (res.applied && res.assetsChanged) {
    renderHost_.invalidateLocalAssets();
  }
  refreshCompositionViews();
  refreshCommandStates();
}

void StudioMainWindow::actionRedo() {
  auto res = document_.redo();
  if (res.applied && res.assetsChanged) {
    renderHost_.invalidateLocalAssets();
  }
  refreshCompositionViews();
  refreshCommandStates();
}

void StudioMainWindow::actionResetSimulation() {
  renderHost_.resetSimulation();
  statusBar()->showMessage(QStringLiteral("Simulation reset"), 2000);
}

void StudioMainWindow::actionExportVideo() {
#ifdef IOTA_ENABLE_VIDEO_EXPORT
  if (exportRunner_.isRunning()) {
    QMessageBox::information(this, QStringLiteral("Export In Progress"),
                             QStringLiteral("An export is already running in the background."));
    return;
  }
  ExportVideoDialog dlg(document_.project(), audio_.durationSeconds(),
                        previewWidth_, previewHeight_, targetFps_, prefs_.fxaaEnabled, this);
  if (dlg.exec() != QDialog::Accepted) return;

  QString err;
  // Pass an O(1) CoW snapshot of Project; editing and viewport churn stay completely safe!
  if (!exportRunner_.startExport(document_.project(), audio_, dlg.settings(),
                                 document_.currentPath(), dlg.probedCapabilities(), &err)) {
    QMessageBox::warning(this, QStringLiteral("Export Failed"), err);
    return;
  }
  if (exportProgressBar_) {
    exportProgressBar_->setVisible(true);
    exportProgressBar_->setRange(0, 0);
    exportProgressBar_->setFormat(QStringLiteral("Starting export..."));
  }
  if (exportCancelBtn_) exportCancelBtn_->setVisible(true);
  statusBar()->showMessage(QStringLiteral("Background export started (independent GL context)"), 4000);
#endif
}

void StudioMainWindow::actionEditCommand(const std::string& commandId) {
  using namespace iota::editor_core;
  auto& proj = document_.project();
  EditResult res;
  if (commandId == cmd::kEditCut) {
    res = edits::cutSelection(proj, selection_, clipboard_, &sysClipboard_);
  } else if (commandId == cmd::kEditCopy) {
    if (timelinePanel_ && timelinePanel_->hasTimelineFocus() && !keySelection_.selectedKeys.empty()) {
      res = edits::copyKeyframes(proj, keySelection_, clipboard_);
    } else {
      res = edits::copySelection(proj, selection_, clipboard_, &sysClipboard_);
    }
  } else if (commandId == cmd::kEditPaste) {
    if (timelinePanel_ && timelinePanel_->hasTimelineFocus() && clipboard_.hasKeyframes()) {
      res = edits::pasteKeyframes(proj, selection_, keySelection_, clipboard_,
                                  selection_.primaryCompIdx, audio_.currentTimeSeconds(), targetFps_);
    } else {
      res = edits::pasteHierarchyClipboard(proj, selection_, clipboard_, &sysClipboard_);
    }
  } else if (commandId == cmd::kEditDuplicate) {
    res = edits::duplicateSelection(proj, selection_);
  } else if (commandId == cmd::kEditDelete) {
    if (timelinePanel_ && timelinePanel_->hasTimelineFocus() && !keySelection_.selectedKeys.empty()) {
      res = edits::deleteKeyframes(proj, keySelection_);
    } else {
      res = edits::deleteSelection(proj, selection_);
    }
  } else if (commandId == cmd::kEditPrecompose) {
    res = edits::precomposeSelection(proj, selection_);
  } else if (commandId == cmd::kEditNudgeUp) {
    res = edits::nudgeSelection(proj, selection_, -1, false);
  } else if (commandId == cmd::kEditNudgeDown) {
    res = edits::nudgeSelection(proj, selection_, 1, false);
  } else if (commandId == cmd::kEditSplitLayer) {
    res = edits::splitSelectedLayers(proj, selection_, selection_.primaryCompIdx, audio_.currentTimeSeconds());
  }

  if (res.mutated) {
    document_.commitSnapshot(res.undoLabel.empty() ? "Edit" : res.undoLabel);
    renderHost_.resetSimulation();
    refreshCompositionViews();
    refreshInspectorSummary();
    refreshCommandStates();
  } else if (res.selectionChanged) {
    refreshCompositionViews();
    refreshInspectorSummary();
  }
  if (!res.statusMessage.empty()) {
    statusBar()->showMessage(QString::fromStdString(res.statusMessage), 3000);
  }
}

void StudioMainWindow::actionTimelineCommand(const std::string& commandId) {
  using namespace iota::editor_core;
  auto& proj = document_.project();
  const double nowSec = audio_.currentTimeSeconds();
  const double durSec = std::max(1.0, audio_.durationSeconds());
  const int ci = std::max(0, selection_.primaryCompIdx);
  EditResult res;

  if (commandId == cmd::kTimelineStepPrev10Frames) {
    actionStepFrames(-10);
    return;
  } else if (commandId == cmd::kTimelineStepNext10Frames) {
    actionStepFrames(10);
    return;
  } else if (commandId == cmd::kTimelineJumpPrevKey || commandId == cmd::kTimelineJumpNextKey) {
    if (auto t = edits::findAdjacentKeyframeGlobalTime(
            proj, selection_, ci, nowSec, targetFps_, commandId == cmd::kTimelineJumpNextKey)) {
      transport_.seekSeconds(audio_, *t);
      updateTimecodeAndHud();
    }
    return;
  } else if (commandId == cmd::kTimelineEasyEase) {
    res = edits::applyEasyEase(proj, keySelection_, iota::model::KeyframeEasing::EaseInOut);
  } else if (commandId == cmd::kTimelineEasyEaseIn) {
    res = edits::applyEasyEase(proj, keySelection_, iota::model::KeyframeEasing::EaseIn);
  } else if (commandId == cmd::kTimelineEasyEaseOut) {
    res = edits::applyEasyEase(proj, keySelection_, iota::model::KeyframeEasing::EaseOut);
  } else if (commandId == cmd::kTimelineSetWorkAreaStart) {
    res = edits::setWorkAreaBound(proj, false, nowSec, durSec);
  } else if (commandId == cmd::kTimelineSetWorkAreaEnd) {
    res = edits::setWorkAreaBound(proj, true, nowSec, durSec);
  } else if (commandId == cmd::kTimelineAddMarker) {
    res = edits::addTimelineMarker(proj, nowSec);
  } else if (commandId == cmd::kTimelineTrimIn) {
    res = edits::trimOrAlignSelectedLayers(proj, selection_, ci, nowSec, false, false);
  } else if (commandId == cmd::kTimelineTrimOut) {
    res = edits::trimOrAlignSelectedLayers(proj, selection_, ci, nowSec, true, false);
  } else if (commandId == cmd::kTimelineAlignIn) {
    res = edits::trimOrAlignSelectedLayers(proj, selection_, ci, nowSec, false, true);
  } else if (commandId == cmd::kTimelineAlignOut) {
    res = edits::trimOrAlignSelectedLayers(proj, selection_, ci, nowSec, true, true);
  }

  if (res.mutated) {
    document_.commitSnapshot(res.undoLabel.empty() ? "Timeline Edit" : res.undoLabel);
    refreshCompositionViews(false);
    if (timelinePanel_) timelinePanel_->refreshFromProject();
    refreshCommandStates();
  }
  if (!res.statusMessage.empty()) {
    statusBar()->showMessage(QString::fromStdString(res.statusMessage), 3000);
  }
}

void StudioMainWindow::actionTogglePlayPause() {
  transport_.togglePlayPause(audio_);
  updatePlayButtonVisual();
}

void StudioMainWindow::actionStop() {
  audio_.stop();
  transport_.resetPlayAccum(0.0);
  updatePlayButtonVisual();
  updateTimecodeAndHud();
}

void StudioMainWindow::actionStepFrames(int delta) {
  transport_.stepFrames(audio_, delta, targetFps_);
  updateTimecodeAndHud();
}

void StudioMainWindow::openSecondaryViewport() {
  auto* win = new QWidget(nullptr, Qt::Window);
  win->setAttribute(Qt::WA_DeleteOnClose, true);
  win->setWindowTitle(QStringLiteral("Iota Studio — Secondary Viewport"));
  win->resize(854, 480);

  auto* layout = new QVBoxLayout(win);
  layout->setContentsMargins(0, 0, 0, 0);
  auto* vp = new ViewportGLWidget(win);
  vp->setHost(&renderHost_);
  vp->setSurfaceTokens(theme_.tokens());
  vp->setHudVisible(false);
  layout->addWidget(vp);

  secondaryViewports_.push_back(win);
  win->show();
}

void StudioMainWindow::showAboutDialog() {
  QMessageBox::about(
      this, QStringLiteral("About Iota Studio"),
      QStringLiteral(
          "<h3>Iota Studio 2.8.0 (Qt 6 Shell — Phase 1)</h3>"
          "<p>Native Qt 6 Widgets frontend backed by persistent offscreen OpenGL 4.5 Core "
          "rendering and UI-independent <code>libs/editor_core</code> services.</p>"
          "<p><b>Qt:</b> %1<br><b>Active Style:</b> %2 (Native: %3)<br><b>GPU:</b> %4</p>")
          .arg(QString::fromLatin1(qVersion()))
          .arg(theme_.activeStyleName())
          .arg(theme_.nativeStyleName())
          .arg(renderHost_.gpuDeviceName()));
}

void StudioMainWindow::onRenderTick() {
  if (shutDown_ || !renderHost_.isInitialized()) {
    return;
  }

  const qint64 nowNs = frameClock_.nsecsElapsed();
  const float dt = std::clamp(static_cast<float>(nowNs - lastTickNs_) * 1e-9f, 1e-4f, 0.1f);
  lastTickNs_ = nowNs;

  transport_.advanceFrame(dt, audio_.isPlaying());
  transport_.enforceWorkAreaLoop(audio_, document_.project().metadata);

  const auto& proj = document_.project();
  const int compIdx = viewportTarget_.resolveCompositionIndex(proj, selection_.primaryCompIdx);
  iota::engine::FrameTiming timing;
  timing.dt = dt;
  timing.totalTimeSec = transport_.totalTimeSec();
  timing.playAccumTimeSec = transport_.playAccumTimeSec();
  timing.fxaaEnabled = prefs_.fxaaEnabled;
  timing.fpsStat = static_cast<float>(targetFps_);
  if (compIdx >= 0 && compIdx < static_cast<int>(proj.compositions.size())) {
    timing.targetCompositionId = proj.compositions[static_cast<size_t>(compIdx)].id;
  }

  renderHost_.renderFrame(proj, audio_, timing, previewWidth_, previewHeight_);

  if (viewport_ && viewport_->isVisible()) {
    viewport_->update();
  }
  secondaryViewports_.erase(
      std::remove_if(secondaryViewports_.begin(), secondaryViewports_.end(),
                     [](const QPointer<QWidget>& w) { return w.isNull(); }),
      secondaryViewports_.end());
  for (auto& win : secondaryViewports_) {
    if (win && win->isVisible()) {
      if (auto* vp = win->findChild<ViewportGLWidget*>()) {
        vp->update();
      }
    }
  }

  // Throttle text/status HUD updates to ~15 Hz to avoid unnecessary Qt layout churn.
  if (nowNs - lastLabelUpdateNs_ >= 66'000'000) {
    lastLabelUpdateNs_ = nowNs;
    updateTimecodeAndHud();
    if (soundKeysPanel_ && soundKeysPanel_->isVisible()) {
      soundKeysPanel_->updateLiveStats(renderHost_.lastStats());
    }
  }
#ifdef IOTA_ENABLE_MCP
  pollMcpLiveBridge();
#endif
}

#ifdef IOTA_ENABLE_MCP
class QtLiveBridgeHost final : public iota::editor_core::ILiveBridgeHost {
 public:
  explicit QtLiveBridgeHost(StudioMainWindow& win) noexcept : win_(win) {}

  int previewWidth() const noexcept override { return win_.previewWidth_; }
  int previewHeight() const noexcept override { return win_.previewHeight_; }
  int targetFps() const noexcept override { return win_.targetFps_; }
  double visOffsetMs() const noexcept override { return 0.0; }

  void setPreviewMetrics(int width, int height, int fps) override {
    if (width > 0) win_.previewWidth_ = width;
    if (height > 0) win_.previewHeight_ = height;
    if (fps > 0) win_.targetFps_ = fps;
  }

  void setProjectBasePath(const std::filesystem::path& path) override {
    win_.renderHost_.setProjectBasePath(path);
  }
  void setMcpOriginalProjectPath(const std::filesystem::path& path) override {
    win_.mcpOriginalProjectPath_ = path;
  }
  void applyProjectMetadata(const iota::model::ProjectMetadata& meta) override {
    if (meta.previewWidth >= 64 && meta.previewHeight >= 64) {
      win_.previewWidth_ = meta.previewWidth;
      win_.previewHeight_ = meta.previewHeight;
    }
    if (meta.targetFps >= 15 && meta.targetFps <= 120) {
      win_.targetFps_ = meta.targetFps;
    }
  }
  void onProjectReplaced() override {
    win_.selection_.selectComposition(0);
    win_.renderHost_.invalidateLocalAssets();
    win_.renderHost_.resetSimulation();
    win_.refreshCompositionViews(true);
    win_.refreshInspectorSummary();
  }
  void onBeforeCommitEdit(bool invalidateAssets, bool resetSim) override {
    win_.selection_.clampToProject(win_.document_.project());
    if (invalidateAssets) win_.renderHost_.invalidateLocalAssets();
    if (resetSim) win_.renderHost_.resetSimulation();
  }
  void pushUndoState(const std::string& label) override {
    win_.document_.commitSnapshot(label);
    win_.refreshCompositionViews(true);
    win_.refreshInspectorSummary();
    win_.refreshCommandStates();
  }
  void performUndo() override { win_.actionUndo(); }
  void performRedo() override { win_.actionRedo(); }
  void recordProjectInLibrary(const std::filesystem::path& path) override {
    win_.recordProjectInLibrary(path);
  }
  void updateWindowTitle() override { win_.refreshWindowTitle(); }
  void setStatusMessage(const std::string& message) override {
    win_.statusBar()->showMessage(QString::fromStdString(message), 4000);
  }

  bool renderPreviewPng(int width,
                        int height,
                        double timeSec,
                        int preRollFrames,
                        bool fxaa,
                        std::vector<uint8_t>& outPng,
                        iota::engine::RenderFrameStats& outStats,
                        std::string* outError,
                        std::string targetCompositionId) override {
    int rw = 0;
    int rh = 0;
    std::vector<uint8_t> rgba;
    if (!win_.renderHost_.renderPreviewRgba(
            win_.document_.project(), win_.audio_, width, height, timeSec,
            preRollFrames, fxaa, 0.0f, win_.targetFps_, rw, rh, rgba, outStats,
            outError, std::move(targetCompositionId))) {
      return false;
    }
    outPng = iota::mcp::encodeRgbaToPng(rw, rh, rgba);
    if (outPng.empty()) {
      if (outError) *outError = "PNG compression failed.";
      return false;
    }
    return true;
  }

  bool exportVideo(const iota::export_video::ExportSettings& settings,
                   std::string* outError,
                   std::string* /*outEncoderUsed*/,
                   bool* /*outUsedFallback*/,
                   std::string* /*outFallbackNotice*/) override {
#ifdef IOTA_ENABLE_VIDEO_EXPORT
    QString err;
    if (!win_.exportRunner_.startExport(win_.document_.project(), win_.audio_, settings,
                                        win_.document_.currentPath(), std::nullopt, &err)) {
      if (outError) *outError = err.toStdString();
      return false;
    }
    win_.exportRunner_.waitForFinished();
    return true;
#else
    (void)settings;
    if (outError) *outError = "Video export is disabled in this build.";
    return false;
#endif
  }

 private:
  StudioMainWindow& win_;
};

bool StudioMainWindow::enableMcpLiveBridge() {
  if (mcpBridgeHost_.isListening()) return true;
  std::filesystem::path origPath;
  std::filesystem::path copyPath;
  std::string saveErr;
  if (!iota::editor_core::prepareMcpWorkingCopy(
          document_, previewWidth_, previewHeight_, targetFps_, origPath, copyPath, &saveErr)) {
    statusBar()->showMessage(QStringLiteral("Failed to create MCP working copy: %1")
                                 .arg(QString::fromStdString(saveErr)), 5000);
    return false;
  }
  if (!origPath.empty()) {
    mcpOriginalProjectPath_ = origPath;
    renderHost_.setProjectBasePath(document_.currentPath());
    recordProjectInLibrary(copyPath);
  }
  document_.commitSnapshot("Before MCP Live Bridge");
  if (!mcpBridgeHost_.start()) {
    statusBar()->showMessage(QStringLiteral("Failed to start MCP Live Bridge listener."), 5000);
    return false;
  }
  refreshWindowTitle();
  statusBar()->showMessage(QStringLiteral("MCP Live Bridge enabled"), 4000);
  return true;
}

void StudioMainWindow::disableMcpLiveBridge(const QString& reason) {
  mcpBridgeHost_.stop();
  mcpOriginalProjectPath_.clear();
  refreshWindowTitle();
  if (!reason.isEmpty()) {
    statusBar()->showMessage(reason, 4000);
  }
}

void StudioMainWindow::pollMcpLiveBridge() {
  if (!mcpBridgeHost_.isListening()) return;
  QtLiveBridgeHost host(*this);
  iota::editor_core::LiveBridgeTarget target(document_, transport_, audio_, host);
  const uint64_t handled = mcpBridgeHost_.requestsHandled();
  mcpBridgeHost_.pollAndDispatch(
      [&](const nlohmann::json& req) {
        return iota::mcp::executeTargetBridgeRequest(target, req, handled);
      },
      8);
}
#endif

void StudioMainWindow::saveWindowSettings() const {
  QSettings settings(kSettingsOrg, kSettingsApp);
  settings.setValue(kKeyGeometry, saveGeometry());
  if (dockManager_) {
    settings.setValue(kKeyDockState, dockManager_->saveLayout());
  }
}

void StudioMainWindow::restoreWindowSettings() {
  QSettings settings(kSettingsOrg, kSettingsApp);
  const QByteArray geom = settings.value(kKeyGeometry).toByteArray();
  if (!geom.isEmpty()) {
    restoreGeometry(geom);
  }
  const QByteArray dockState = settings.value(kKeyDockState).toByteArray();
  if (dockState.isEmpty() || !dockManager_->restoreLayout(dockState)) {
    dockManager_->resetDefaultLayout();
  }
}

}  // namespace iota::studio_qt
