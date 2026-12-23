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

#include "hierarchy_model.hpp"

#include "iota/editor_core/clipboard_service.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/model/scene.hpp"

#include <QString>
#include <QWidget>

class QLineEdit;
class QPushButton;
class QTreeView;

namespace iota::studio_qt {

/// Dockable Project/Hierarchy panel wrapping HierarchyModel with full layer/composition
/// CRUD, context menu, inline rename, visibility/lock/solo toggles, and filter bar.
class HierarchyPanel : public QWidget {
  Q_OBJECT

 public:
  HierarchyPanel(iota::model::Project* project,
                 iota::editor_core::ElementSelection* selection,
                 iota::editor_core::ClipboardService* clipboard,
                 iota::editor_core::ISystemClipboard* sysClipboard,
                 QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void refreshFromModel(bool preserveExpansion = true);
  void syncSelectionFromModel();

  void actionAddLayer(iota::model::ElementType type);
  void actionAddComposition();
  void actionDuplicateComposition(int compIdx);
  void actionDeleteComposition(int compIdx);
  void actionSetMainComposition(int compIdx);
  void actionToggleLockSelected();
  void actionSoloSelected();
  void actionToggleVisibleSelected();

  [[nodiscard]] HierarchyModel* model() const noexcept { return model_; }

 Q_SIGNALS:
  void selectionChanged();
  void documentMutated(const QString& undoLabel, bool invalidateAssets, bool resetSim);
  void statusMessage(const QString& message);
  void requestEditCommand(const QString& commandId);

 private:
  void applyFilter();
  void showContextMenu(const QPoint& pos);
  int activeTargetCompIndex() const;

  iota::model::Project* project_ = nullptr;
  iota::editor_core::ElementSelection* selection_ = nullptr;
  iota::editor_core::ClipboardService* clipboard_ = nullptr;
  iota::editor_core::ISystemClipboard* sysClipboard_ = nullptr;

  HierarchyModel* model_ = nullptr;
  QTreeView* tree_ = nullptr;
  QLineEdit* filterEdit_ = nullptr;
  bool syncing_ = false;
};

}  // namespace iota::studio_qt
