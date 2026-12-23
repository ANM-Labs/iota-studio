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

#include "hierarchy_model.hpp"

#include <QFont>

namespace iota::studio_qt {

HierarchyModel::HierarchyModel(iota::model::Project* project, QObject* parent)
    : QAbstractItemModel(parent), project_(project) {}

void HierarchyModel::setProject(iota::model::Project* project) {
  beginResetModel();
  project_ = project;
  endResetModel();
}

void HierarchyModel::reloadModel() {
  beginResetModel();
  endResetModel();
}

QModelIndex HierarchyModel::indexForComposition(int compIdx, int column) const {
  if (!project_ || compIdx < 0 || compIdx >= static_cast<int>(project_->compositions.size())) {
    return {};
  }
  if (column < 0 || column >= ColCount) {
    return {};
  }
  return createIndex(compIdx, column, kCompRootId);
}

QModelIndex HierarchyModel::indexForElement(int compIdx, int elemIdx, int column) const {
  if (!project_ || compIdx < 0 || compIdx >= static_cast<int>(project_->compositions.size())) {
    return {};
  }
  const auto& elems = project_->compositions[static_cast<size_t>(compIdx)].elements;
  if (elemIdx < 0 || elemIdx >= static_cast<int>(elems.size()) || column < 0 || column >= ColCount) {
    return {};
  }
  return createIndex(elemIdx, column, static_cast<quintptr>(compIdx));
}

bool HierarchyModel::isCompositionIndex(const QModelIndex& idx) const noexcept {
  return idx.isValid() && idx.internalId() == kCompRootId;
}

int HierarchyModel::compositionIndexFor(const QModelIndex& idx) const noexcept {
  if (!idx.isValid()) return -1;
  if (idx.internalId() == kCompRootId) return idx.row();
  return static_cast<int>(idx.internalId());
}

iota::model::ElementRef HierarchyModel::refForIndex(const QModelIndex& idx) const noexcept {
  if (!idx.isValid()) return {};
  if (idx.internalId() == kCompRootId) return {idx.row(), -1};
  return {static_cast<int>(idx.internalId()), idx.row()};
}

QModelIndex HierarchyModel::index(int row, int column, const QModelIndex& parent) const {
  if (!project_ || row < 0 || column < 0 || column >= ColCount) {
    return {};
  }
  if (!parent.isValid()) {
    if (row >= static_cast<int>(project_->compositions.size())) return {};
    return createIndex(row, column, kCompRootId);
  }
  if (parent.internalId() == kCompRootId && parent.column() == 0) {
    const int ci = parent.row();
    if (ci < 0 || ci >= static_cast<int>(project_->compositions.size())) return {};
    if (row >= static_cast<int>(project_->compositions[static_cast<size_t>(ci)].elements.size())) return {};
    return createIndex(row, column, static_cast<quintptr>(ci));
  }
  return {};
}

QModelIndex HierarchyModel::parent(const QModelIndex& child) const {
  if (!project_ || !child.isValid() || child.internalId() == kCompRootId) {
    return {};
  }
  const int ci = static_cast<int>(child.internalId());
  if (ci < 0 || ci >= static_cast<int>(project_->compositions.size())) {
    return {};
  }
  return createIndex(ci, 0, kCompRootId);
}

int HierarchyModel::rowCount(const QModelIndex& parent) const {
  if (!project_) return 0;
  if (!parent.isValid()) {
    return static_cast<int>(project_->compositions.size());
  }
  if (parent.internalId() == kCompRootId && parent.column() == 0) {
    const int ci = parent.row();
    if (ci >= 0 && ci < static_cast<int>(project_->compositions.size())) {
      return static_cast<int>(project_->compositions[static_cast<size_t>(ci)].elements.size());
    }
  }
  return 0;
}

int HierarchyModel::columnCount(const QModelIndex& /*parent*/) const {
  return ColCount;
}

QVariant HierarchyModel::data(const QModelIndex& index, int role) const {
  if (!project_ || !index.isValid()) return {};

  if (isCompositionIndex(index)) {
    const int ci = index.row();
    if (ci < 0 || ci >= static_cast<int>(project_->compositions.size())) return {};
    const auto& comp = project_->compositions[static_cast<size_t>(ci)];
    if (role == Qt::DisplayRole || role == Qt::EditRole) {
      if (index.column() == ColName) {
        if (role == Qt::DisplayRole && comp.id == project_->metadata.mainCompositionId &&
            !comp.id.empty()) {
          return QString::fromStdString(comp.displayName) + QStringLiteral("  [Main]");
        }
        return QString::fromStdString(comp.displayName);
      }
      if (index.column() == ColType) {
        return QStringLiteral("Comp (%1)").arg(comp.elements.size());
      }
    } else if (role == Qt::FontRole && index.column() == ColName) {
      QFont f;
      f.setBold(true);
      return f;
    } else if (role == Qt::ToolTipRole && index.column() == ColName) {
      return QStringLiteral("ID: %1\nMode: %2\nLayers: %3")
          .arg(QString::fromStdString(comp.id))
          .arg(QString::fromStdString(comp.environmentMode))
          .arg(comp.elements.size());
    }
    return {};
  }

  const int ci = static_cast<int>(index.internalId());
  const int ei = index.row();
  if (ci < 0 || ci >= static_cast<int>(project_->compositions.size())) return {};
  const auto& elems = project_->compositions[static_cast<size_t>(ci)].elements;
  if (ei < 0 || ei >= static_cast<int>(elems.size())) return {};
  const auto& el = elems[static_cast<size_t>(ei)];

  if (role == Qt::DisplayRole || role == Qt::EditRole) {
    if (index.column() == ColName) {
      const bool locked = el.props.getBool("locked", false);
      if (role == Qt::DisplayRole && locked) {
        return QString::fromStdString(el.displayName) + QStringLiteral(" [L]");
      }
      return QString::fromStdString(el.displayName);
    }
    if (index.column() == ColType) {
      return QString::fromStdString(el.typeName);
    }
  } else if (role == Qt::CheckStateRole && index.column() == ColVisible) {
    return el.props.getBool("visible", true) ? Qt::Checked : Qt::Unchecked;
  } else if (role == Qt::ToolTipRole && index.column() == ColName) {
    return QStringLiteral("%1 [%2]\nRuntime ID: %3%4")
        .arg(QString::fromStdString(el.displayName))
        .arg(QString::fromStdString(el.typeName))
        .arg(el.runtimeId())
        .arg(el.effects.empty() ? QString{} : QStringLiteral("\nInline FX: %1").arg(el.effects.size()));
  }
  return {};
}

QVariant HierarchyModel::headerData(int section, Qt::Orientation orientation, int role) const {
  if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
    return {};
  }
  switch (section) {
    case ColName: return QStringLiteral("Name");
    case ColType: return QStringLiteral("Type");
    case ColVisible: return QStringLiteral("Vis");
    default: return {};
  }
}

Qt::ItemFlags HierarchyModel::flags(const QModelIndex& index) const {
  if (!index.isValid()) return Qt::NoItemFlags;
  Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
  if (index.column() == ColName) {
    f |= Qt::ItemIsEditable;
  } else if (index.column() == ColVisible && !isCompositionIndex(index)) {
    f |= Qt::ItemIsUserCheckable;
  }
  return f;
}

bool HierarchyModel::setData(const QModelIndex& index, const QVariant& value, int role) {
  if (!project_ || !index.isValid()) return false;

  if (index.column() == ColName && role == Qt::EditRole) {
    const std::string newName = value.toString().trimmed().toStdString();
    if (newName.empty()) return false;
    if (isCompositionIndex(index)) {
      if (iota::model::renameComposition(*project_, index.row(), newName)) {
        Q_EMIT dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
        Q_EMIT modelEdited(QStringLiteral("Rename Composition"));
        return true;
      }
    } else {
      const iota::model::ElementRef ref = refForIndex(index);
      if (iota::model::renameElement(*project_, ref, newName)) {
        Q_EMIT dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
        Q_EMIT modelEdited(QStringLiteral("Rename Layer"));
        return true;
      }
    }
    return false;
  }

  if (index.column() == ColVisible && role == Qt::CheckStateRole && !isCompositionIndex(index)) {
    const bool vis = (value.toInt() == Qt::Checked);
    const iota::model::ElementRef ref = refForIndex(index);
    if (iota::model::setElementsVisible(*project_, {ref}, vis)) {
      Q_EMIT dataChanged(index, index, {Qt::CheckStateRole});
      Q_EMIT modelEdited(vis ? QStringLiteral("Show Layer") : QStringLiteral("Hide Layer"));
      return true;
    }
  }
  return false;
}

}  // namespace iota::studio_qt
