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

#include "svg_icon_engine.hpp"
#include "timeline_strip_widget.hpp"
#include "viewport_gl_widget.hpp"
#include "workspace_dock_manager.hpp"

#include "iota/audio/audio_decoder.hpp"
#include "iota/core/utf8_path.hpp"
#include "iota/model/scene.hpp"
#include "iota/preset_io/preset_io.hpp"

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
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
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
constexpr const char* kKeyDockState = "window/qtDockState";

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
  commands_.registerCommand({std::string(kTimelineTogglePlay), "Play / Pause", "Playback", "Space", nullptr,
                             [this]() { actionTogglePlayPause(); }});
  commands_.registerCommand({"playback.stop", "Stop", "Playback", "", nullptr,
                             [this]() { actionStop(); }});
  commands_.registerCommand({std::string(kTimelineStepPrevFrame), "Step Back 1 Frame", "Playback", "Left", nullptr,
                             [this]() { actionStepFrames(-1); }});
  commands_.registerCommand({std::string(kTimelineStepNextFrame), "Step Forward 1 Frame", "Playback", "Right", nullptr,
                             [this]() { actionStepFrames(1); }});
}

void StudioMainWindow::setupUi() {
  viewport_ = new ViewportGLWidget(this);
  setCentralWidget(viewport_);

  dockManager_ = new WorkspaceDockManager(this, this);

  // Left dock: Project / Compositions browser
  auto* projectPanel = new QWidget(this);
  auto* projLayout = new QVBoxLayout(projectPanel);
  projLayout->setContentsMargins(6, 6, 6, 6);
  compTree_ = new QTreeWidget(projectPanel);
  compTree_->setHeaderLabels({QStringLiteral("Composition"), QStringLiteral("Layers")});
  compTree_->header()->setStretchLastSection(false);
  compTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  compTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  compTree_->setRootIsDecorated(false);
  connect(compTree_, &QTreeWidget::currentItemChanged, this,
          [this](QTreeWidgetItem* current, QTreeWidgetItem* /*prev*/) {
            if (updatingUi_ || !current) return;
            const int compIdx = current->data(0, Qt::UserRole).toInt();
            selection_.selectComposition(compIdx);
            if (!viewportTarget_.viewportCompLocked &&
                compIdx >= 0 && compIdx < static_cast<int>(document_.project().compositions.size())) {
              viewportTarget_.viewportCompId = document_.project().compositions[static_cast<size_t>(compIdx)].id;
            }
            refreshInspectorSummary();
            refreshCompositionViews();
          });
  projLayout->addWidget(compTree_);
  dockManager_->registerPanel(QStringLiteral("project"), QStringLiteral("Project"),
                              projectPanel, Qt::LeftDockWidgetArea, true);

  // Right dock: Phase 1 Inspector shell & Theme/GL diagnostics
  auto* inspPanel = new QWidget(this);
  auto* inspLayout = new QVBoxLayout(inspPanel);
  inspLayout->setContentsMargins(8, 8, 8, 8);
  auto* infoBox = new QGroupBox(QStringLiteral("Phase 1 Shell Diagnostics"), inspPanel);
  auto* infoLayout = new QVBoxLayout(infoBox);
  inspectorSummaryLabel_ = new QLabel(infoBox);
  inspectorSummaryLabel_->setWordWrap(true);
  inspectorSummaryLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  infoLayout->addWidget(inspectorSummaryLabel_);
  inspLayout->addWidget(infoBox);
  inspLayout->addStretch(1);
  dockManager_->registerPanel(QStringLiteral("inspector"), QStringLiteral("Inspector"),
                              inspPanel, Qt::RightDockWidgetArea, true);

  // Bottom dock: Token-painted Timeline strip
  timelineStrip_ = new TimelineStripWidget(this);
  connect(timelineStrip_, &TimelineStripWidget::seekRequested, this, [this](double sec) {
    transport_.seekSeconds(audio_, sec);
    updateTimecodeAndHud();
  });
  dockManager_->registerPanel(QStringLiteral("timeline"), QStringLiteral("Timeline"),
                              timelineStrip_, Qt::BottomDockWidgetArea, true);

  statusStatsLabel_ = new QLabel(this);
  statusBar()->addPermanentWidget(statusStatsLabel_);
}

void StudioMainWindow::setupMenusAndToolbar() {
  using namespace iota::editor_core::cmd;

  auto* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
  auto* actNew = fileMenu->addAction(makeTintedIcon(theme_, IconId::New), QStringLiteral("&New Project"));
  actNew->setShortcut(QKeySequence::New);
  connect(actNew, &QAction::triggered, this, [this]() { commands_.execute(kFileNew); });

  auto* actOpen = fileMenu->addAction(makeTintedIcon(theme_, IconId::Open), QStringLiteral("&Open Project..."));
  actOpen->setShortcut(QKeySequence::Open);
  connect(actOpen, &QAction::triggered, this, [this]() { commands_.execute(kFileOpen); });

  auto* actOpenAudio = fileMenu->addAction(QStringLiteral("Open &Audio..."));
  connect(actOpenAudio, &QAction::triggered, this, [this]() { actionOpenAudio(); });

  auto* actTone = fileMenu->addAction(QStringLiteral("Load 110 Hz Synth &Test Tone"));
  connect(actTone, &QAction::triggered, this, [this]() { actionLoadTestTone(); });

  fileMenu->addSeparator();
  actSave_ = fileMenu->addAction(makeTintedIcon(theme_, IconId::Save), QStringLiteral("&Save Project"));
  actSave_->setShortcut(QKeySequence::Save);
  connect(actSave_, &QAction::triggered, this, [this]() { commands_.execute(kFileSave); });

  auto* actSaveAs = fileMenu->addAction(QStringLiteral("Save Project &As..."));
  actSaveAs->setShortcut(QKeySequence::SaveAs);
  connect(actSaveAs, &QAction::triggered, this, [this]() { commands_.execute(kFileSaveAs); });

  fileMenu->addSeparator();
  auto* actQuit = fileMenu->addAction(QStringLiteral("&Quit"));
  actQuit->setShortcut(QKeySequence::Quit);
  connect(actQuit, &QAction::triggered, this, &QWidget::close);

  auto* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
  actUndo_ = editMenu->addAction(makeTintedIcon(theme_, IconId::Undo), QStringLiteral("&Undo"));
  actUndo_->setShortcut(QKeySequence::Undo);
  connect(actUndo_, &QAction::triggered, this, [this]() { commands_.execute(kEditUndo); });

  actRedo_ = editMenu->addAction(makeTintedIcon(theme_, IconId::Redo), QStringLiteral("&Redo"));
  actRedo_->setShortcut(QKeySequence::Redo);
  connect(actRedo_, &QAction::triggered, this, [this]() { commands_.execute(kEditRedo); });

  editMenu->addSeparator();
  auto* actResetSim = editMenu->addAction(makeTintedIcon(theme_, IconId::ResetSim),
                                          QStringLiteral("Reset &Simulation"));
  connect(actResetSim, &QAction::triggered, this, [this]() { actionResetSimulation(); });

  auto* playMenu = menuBar()->addMenu(QStringLiteral("&Playback"));
  actPlayPause_ = playMenu->addAction(makeTintedIcon(theme_, IconId::Play), QStringLiteral("&Play / Pause"));
  actPlayPause_->setShortcut(Qt::Key_Space);
  connect(actPlayPause_, &QAction::triggered, this, [this]() { commands_.execute(kTimelineTogglePlay); });

  auto* actStop = playMenu->addAction(makeTintedIcon(theme_, IconId::Stop), QStringLiteral("&Stop"));
  connect(actStop, &QAction::triggered, this, [this]() { commands_.execute("playback.stop"); });

  auto* actStepBack = playMenu->addAction(makeTintedIcon(theme_, IconId::StepBack),
                                          QStringLiteral("Step &Back 1 Frame"));
  connect(actStepBack, &QAction::triggered, this, [this]() { commands_.execute(kTimelineStepPrevFrame); });

  auto* actStepFwd = playMenu->addAction(makeTintedIcon(theme_, IconId::StepForward),
                                         QStringLiteral("Step &Forward 1 Frame"));
  connect(actStepFwd, &QAction::triggered, this, [this]() { commands_.execute(kTimelineStepNextFrame); });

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

  auto* actResetLayout = viewMenu->addAction(makeTintedIcon(theme_, IconId::Layout),
                                             QStringLiteral("&Reset Workspace Layout"));
  connect(actResetLayout, &QAction::triggered, this, [this]() {
    dockManager_->resetDefaultLayout();
  });

  auto* helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));
  auto* actAbout = helpMenu->addAction(QStringLiteral("&About Iota Studio"));
  connect(actAbout, &QAction::triggered, this, [this]() { showAboutDialog(); });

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
  if (timelineStrip_) {
    timelineStrip_->setSurfaceTokens(tokens);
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
  statusBar()->showMessage(QStringLiteral("Opened %1").arg(QString::fromStdString(iota::core::pathFilenameUtf8(path))), 4000);
  return true;
}

void StudioMainWindow::refreshWindowTitle() {
  const auto& raw = document_.project().metadata.name;
  const QString name = raw.empty() ? QStringLiteral("Untitled Project") : QString::fromStdString(raw);
  const QString dirtyMark = document_.isDirty() ? QStringLiteral(" *") : QString{};
  setWindowTitle(QStringLiteral("Iota Studio (Qt 6) — %1%2").arg(name, dirtyMark));
}

void StudioMainWindow::refreshCompositionViews() {
  updatingUi_ = true;
  const auto& comps = document_.project().compositions;

  if (compTree_) {
    compTree_->clear();
    for (int i = 0; i < static_cast<int>(comps.size()); ++i) {
      const auto& c = comps[static_cast<size_t>(i)];
      auto* item = new QTreeWidgetItem(compTree_);
      item->setText(0, QString::fromStdString(c.displayName));
      item->setText(1, QString::number(c.elements.size()));
      item->setData(0, Qt::UserRole, i);
      if (i == selection_.primaryCompIdx) {
        compTree_->setCurrentItem(item);
      }
    }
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

  if (timelineStrip_) {
    const int activeIdx = viewportTarget_.resolveCompositionIndex(document_.project(), selection_.primaryCompIdx);
    const int layers = (activeIdx >= 0 && activeIdx < static_cast<int>(comps.size()))
                           ? static_cast<int>(comps[static_cast<size_t>(activeIdx)].elements.size())
                           : 0;
    timelineStrip_->setLayerCount(layers);
  }
  updatingUi_ = false;
}

void StudioMainWindow::refreshInspectorSummary() {
  if (!inspectorSummaryLabel_) return;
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

  inspectorSummaryLabel_->setText(
      QStringLiteral(
          "<b>Composition:</b> %1 (%2 layers)%3<br>"
          "<b>Resolution:</b> %4×%5 @ %6 fps<br>"
          "<b>Color Scheme:</b> %7 (%8)<br>"
          "<b>Widget Style:</b> %9<br>"
          "<b>GPU:</b> %10<br>"
          "<b>OpenGL:</b> %11<br><br>"
          "<i>Full schema-driven Inspector arrives in Phase 2.</i>")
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
  const double durSec = std::max(1.0, audio_.durationSeconds());
  if (timecodeLabel_) {
    const std::string tc = iota::editor_core::TransportController::formatTimecode(
        curSec, targetFps_, iota::editor_core::TimecodeFormat::Smpte);
    timecodeLabel_->setText(QStringLiteral("  %1  ").arg(QString::fromStdString(tc)));
  }

  const auto& meta = document_.project().metadata;
  if (timelineStrip_) {
    const double waEnd = meta.workAreaEndSec > meta.workAreaStartSec ? meta.workAreaEndSec : durSec;
    timelineStrip_->setTimeState(curSec, durSec, meta.workAreaStartSec, waEnd, meta.workAreaLoop);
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
    statusBar()->showMessage(QStringLiteral("Saved project"), 3000);
  }
}

void StudioMainWindow::actionSaveProjectAs() {
  const QString chosen = QFileDialog::getSaveFileName(
      this, QStringLiteral("Save Project As"), QStringLiteral("untitled.iota"),
      QStringLiteral("Iota Project (*.iota);;All Files (*)"));
  if (chosen.isEmpty()) return;
  std::string err;
  if (!document_.saveToFile(iota::core::pathFromUtf8(chosen.toStdString()), previewWidth_, previewHeight_, targetFps_, &err)) {
    QMessageBox::warning(this, QStringLiteral("Save Failed"), QString::fromStdString(err));
  } else {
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
  timing.fxaaEnabled = true;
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
  }
}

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
