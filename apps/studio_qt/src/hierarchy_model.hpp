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

#include "iota/model/hierarchy_ops.hpp"
#include "iota/model/scene.hpp"

#include <QAbstractItemModel>
#include <QString>

#include <limits>

namespace iota::studio_qt {

/// Two-level QAbstractItemModel representing Project::compositions and each Composition::elements.
class HierarchyModel : public QAbstractItemModel {
  Q_OBJECT

 public:
  enum Column {
    ColName = 0,
    ColType = 1,
    ColVisible = 2,
    ColCount = 3,
  };

  explicit HierarchyModel(iota::model::Project* project, QObject* parent = nullptr);

  void setProject(iota::model::Project* project);
  void reloadModel();

  [[nodiscard]] QModelIndex indexForComposition(int compIdx, int column = 0) const;
  [[nodiscard]] QModelIndex indexForElement(int compIdx, int elemIdx, int column = 0) const;
  [[nodiscard]] bool isCompositionIndex(const QModelIndex& idx) const noexcept;
  [[nodiscard]] int compositionIndexFor(const QModelIndex& idx) const noexcept;
  [[nodiscard]] iota::model::ElementRef refForIndex(const QModelIndex& idx) const noexcept;

  QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
  QModelIndex parent(const QModelIndex& child) const override;
  int rowCount(const QModelIndex& parent = QModelIndex()) const override;
  int columnCount(const QModelIndex& parent = QModelIndex()) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
  QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
  Qt::ItemFlags flags(const QModelIndex& index) const override;
  bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;

 Q_SIGNALS:
  void modelEdited(const QString& undoLabel);

 private:
  static constexpr quintptr kCompRootId = std::numeric_limits<quintptr>::max();

  iota::model::Project* project_ = nullptr;
};

}  // namespace iota::studio_qt
