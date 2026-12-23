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

#include "iota/editor_core/selection_model.hpp"
#include "iota/model/scene.hpp"

#include <QHash>
#include <QPixmap>
#include <QString>
#include <QWidget>

class QLineEdit;
class QListWidget;

namespace iota::studio_qt {

/// Dockable project asset browser displaying Project::localAssets with a CPU-side
/// QImage/QPixmap thumbnail cache (zero extra OpenGL context load).
class AssetBrowserPanel : public QWidget {
  Q_OBJECT

 public:
  AssetBrowserPanel(iota::model::Project* project,
                    iota::editor_core::ElementSelection* selection,
                    QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void refreshAssets();

  void actionImportAsset();
  void actionAssignToSelectedLayer();
  void actionRenameSelected();
  void actionDeleteSelected();
  void actionCleanUnused();

 Q_SIGNALS:
  void assetsChanged(const QString& undoLabel, bool invalidateAssets);
  void statusMessage(const QString& message);

 private:
  [[nodiscard]] QString selectedAssetName() const;
  [[nodiscard]] QPixmap thumbnailFor(const std::string& name, const iota::model::SharedBytes& bytes);
  void showContextMenu(const QPoint& pos);

  iota::model::Project* project_ = nullptr;
  iota::editor_core::ElementSelection* selection_ = nullptr;
  QLineEdit* filterEdit_ = nullptr;
  QListWidget* listWidget_ = nullptr;
  QHash<QString, QPixmap> thumbCache_;
};

}  // namespace iota::studio_qt
