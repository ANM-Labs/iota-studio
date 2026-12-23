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

#include "hierarchy_panel.hpp"

#include "iota/editor_core/command_registry.hpp"
#include "iota/model/hierarchy_ops.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <set>
#include <string>
#include <vector>

namespace iota::studio_qt {

HierarchyPanel::HierarchyPanel(iota::model::Project* project,
                               iota::editor_core::ElementSelection* selection,
                               iota::editor_core::ClipboardService* clipboard,
                               iota::editor_core::ISystemClipboard* sysClipboard,
                               QWidget* parent)
    : QWidget(parent),
      project_(project),
      selection_(selection),
      clipboard_(clipboard),
      sysClipboard_(sysClipboard) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(4);

  auto* bar = new QHBoxLayout();
  bar->setSpacing(3);

  auto* btnAddLayer = new QPushButton(QStringLiteral("+ Layer"), this);
  auto* addLayerMenu = new QMenu(btnAddLayer);
  for (iota::model::ElementType type : iota::model::addableElementTypes()) {
    const std::string name(iota::model::elementTypeToString(type));
    auto* act = addLayerMenu->addAction(QString::fromStdString(name));
    connect(act, &QAction::triggered, this, [this, type]() { actionAddLayer(type); });
  }
  btnAddLayer->setMenu(addLayerMenu);
  bar->addWidget(btnAddLayer);

  auto* btnAddComp = new QPushButton(QStringLiteral("+ Comp"), this);
  connect(btnAddComp, &QPushButton::clicked, this, [this]() { actionAddComposition(); });
  bar->addWidget(btnAddComp);

  auto* btnDup = new QPushButton(QStringLiteral("Dup"), this);
  btnDup->setToolTip(QStringLiteral("Duplicate selected layer(s) (Ctrl+D)"));
  connect(btnDup, &QPushButton::clicked, this, [this]() {
    Q_EMIT requestEditCommand(QString::fromLatin1(iota::editor_core::cmd::kEditDuplicate.data(),
                                                  iota::editor_core::cmd::kEditDuplicate.size()));
  });
  bar->addWidget(btnDup);

  auto* btnDel = new QPushButton(QStringLiteral("Del"), this);
  btnDel->setToolTip(QStringLiteral("Delete selected layer(s) (Delete)"));
  connect(btnDel, &QPushButton::clicked, this, [this]() {
    Q_EMIT requestEditCommand(QString::fromLatin1(iota::editor_core::cmd::kEditDelete.data(),
                                                  iota::editor_core::cmd::kEditDelete.size()));
  });
  bar->addWidget(btnDel);

  auto* btnPre = new QPushButton(QStringLiteral("Pre"), this);
  btnPre->setToolTip(QStringLiteral("Pre-compose selected layer(s) (Ctrl+Shift+C)"));
  connect(btnPre, &QPushButton::clicked, this, [this]() {
    Q_EMIT requestEditCommand(QString::fromLatin1(iota::editor_core::cmd::kEditPrecompose.data(),
                                                  iota::editor_core::cmd::kEditPrecompose.size()));
  });
  bar->addWidget(btnPre);

  auto* btnUp = new QPushButton(QStringLiteral("^"), this);
  btnUp->setFixedWidth(26);
  btnUp->setToolTip(QStringLiteral("Move layer up"));
  connect(btnUp, &QPushButton::clicked, this, [this]() {
    Q_EMIT requestEditCommand(QString::fromLatin1(iota::editor_core::cmd::kEditNudgeUp.data(),
                                                  iota::editor_core::cmd::kEditNudgeUp.size()));
  });
  bar->addWidget(btnUp);

  auto* btnDown = new QPushButton(QStringLiteral("v"), this);
  btnDown->setFixedWidth(26);
  btnDown->setToolTip(QStringLiteral("Move layer down"));
  connect(btnDown, &QPushButton::clicked, this, [this]() {
    Q_EMIT requestEditCommand(QString::fromLatin1(iota::editor_core::cmd::kEditNudgeDown.data(),
                                                  iota::editor_core::cmd::kEditNudgeDown.size()));
  });
  bar->addWidget(btnDown);
  root->addLayout(bar);

  filterEdit_ = new QLineEdit(this);
  filterEdit_->setPlaceholderText(QStringLiteral("Filter layers or compositions..."));
  filterEdit_->setClearButtonEnabled(true);
  connect(filterEdit_, &QLineEdit::textChanged, this, [this]() { applyFilter(); });
  root->addWidget(filterEdit_);

  model_ = new HierarchyModel(project_, this);
  connect(model_, &HierarchyModel::modelEdited, this, [this](const QString& label) {
    Q_EMIT documentMutated(label, false, false);
  });

  tree_ = new QTreeView(this);
  tree_->setModel(model_);
  tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  tree_->setSelectionBehavior(QAbstractItemView::SelectRows);
  tree_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
  tree_->setContextMenuPolicy(Qt::CustomContextMenu);
  tree_->header()->setStretchLastSection(false);
  tree_->header()->setSectionResizeMode(HierarchyModel::ColName, QHeaderView::Stretch);
  tree_->header()->setSectionResizeMode(HierarchyModel::ColType, QHeaderView::ResizeToContents);
  tree_->header()->setSectionResizeMode(HierarchyModel::ColVisible, QHeaderView::ResizeToContents);
  tree_->expandAll();

  connect(tree_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
    if (syncing_ || !selection_ || !project_) return;
    const auto rows = tree_->selectionModel()->selectedRows(0);
    if (rows.isEmpty()) return;

    std::vector<iota::model::ElementRef> elemRefs;
    int compOnlyIdx = -1;
    for (const QModelIndex& idx : rows) {
      if (model_->isCompositionIndex(idx)) {
        compOnlyIdx = idx.row();
      } else {
        elemRefs.push_back(model_->refForIndex(idx));
      }
    }
    if (!elemRefs.empty()) {
      selection_->setSelection(elemRefs, elemRefs.front().compIdx);
    } else if (compOnlyIdx >= 0) {
      selection_->selectComposition(compOnlyIdx);
    }
    Q_EMIT selectionChanged();
  });

  connect(tree_, &QTreeView::customContextMenuRequested, this, &HierarchyPanel::showContextMenu);
  root->addWidget(tree_, 1);
}

void HierarchyPanel::setProject(iota::model::Project* project) {
  project_ = project;
  syncing_ = true;
  model_->setProject(project_);
  tree_->expandAll();
  syncing_ = false;
  applyFilter();
  syncSelectionFromModel();
}

void HierarchyPanel::refreshFromModel(bool preserveExpansion) {
  std::set<int> expandedComps;
  if (preserveExpansion && project_) {
    for (int ci = 0; ci < model_->rowCount(); ++ci) {
      if (tree_->isExpanded(model_->indexForComposition(ci))) {
        expandedComps.insert(ci);
      }
    }
  }
  syncing_ = true;
  model_->reloadModel();
  if (preserveExpansion && !expandedComps.empty()) {
    for (int ci : expandedComps) {
      const QModelIndex idx = model_->indexForComposition(ci);
      if (idx.isValid()) tree_->expand(idx);
    }
  } else {
    tree_->expandAll();
  }
  syncing_ = false;
  applyFilter();
  syncSelectionFromModel();
}

void HierarchyPanel::syncSelectionFromModel() {
  if (!selection_ || !tree_->selectionModel()) return;
  syncing_ = true;
  auto* sm = tree_->selectionModel();
  sm->clearSelection();

  if (!selection_->selectedElements.empty()) {
    QModelIndex first;
    for (const auto& ref : selection_->selectedElements) {
      const QModelIndex idx = model_->indexForElement(ref.compIdx, ref.elemIdx, 0);
      if (idx.isValid()) {
        if (!first.isValid()) first = idx;
        tree_->expand(model_->indexForComposition(ref.compIdx));
        sm->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
      }
    }
    if (first.isValid()) {
      sm->setCurrentIndex(first, QItemSelectionModel::NoUpdate);
    }
  } else if (selection_->primaryCompIdx >= 0) {
    const QModelIndex cidx = model_->indexForComposition(selection_->primaryCompIdx, 0);
    if (cidx.isValid()) {
      sm->select(cidx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
      sm->setCurrentIndex(cidx, QItemSelectionModel::NoUpdate);
    }
  }
  syncing_ = false;
}

void HierarchyPanel::applyFilter() {
  if (!project_) return;
  const QString q = filterEdit_->text().trimmed().toLower();
  const int compCount = model_->rowCount();
  for (int ci = 0; ci < compCount; ++ci) {
    const QModelIndex cidx = model_->indexForComposition(ci);
    const QString compName = model_->data(cidx, Qt::DisplayRole).toString().toLower();
    const bool compMatch = q.isEmpty() || compName.contains(q);
    int visibleChildren = 0;
    const int childCount = model_->rowCount(cidx);
    for (int ei = 0; ei < childCount; ++ei) {
      const QModelIndex eidx = model_->indexForElement(ci, ei, 0);
      const QModelIndex tidx = model_->indexForElement(ci, ei, 1);
      const QString eName = model_->data(eidx, Qt::DisplayRole).toString().toLower();
      const QString eType = model_->data(tidx, Qt::DisplayRole).toString().toLower();
      const bool hide = !q.isEmpty() && !compMatch && !eName.contains(q) && !eType.contains(q);
      tree_->setRowHidden(ei, cidx, hide);
      if (!hide) ++visibleChildren;
    }
    const bool hideComp = !q.isEmpty() && !compMatch && visibleChildren == 0;
    tree_->setRowHidden(ci, QModelIndex(), hideComp);
    if (!q.isEmpty() && visibleChildren > 0) {
      tree_->expand(cidx);
    }
  }
}

int HierarchyPanel::activeTargetCompIndex() const {
  if (!project_ || project_->compositions.empty()) return -1;
  if (selection_ && selection_->primaryCompIdx >= 0 &&
      selection_->primaryCompIdx < static_cast<int>(project_->compositions.size())) {
    return selection_->primaryCompIdx;
  }
  return 0;
}

void HierarchyPanel::actionAddLayer(iota::model::ElementType type) {
  if (!project_ || !selection_) return;
  const int ci = activeTargetCompIndex();
  if (ci < 0) return;

  auto el = iota::model::createDefaultElement(type);
  iota::model::assignFreshElementId(*project_, el);
  iota::model::ensureLayerOpacityProperty(el);
  auto& elems = project_->compositions[static_cast<size_t>(ci)].elements;
  const int insertIdx = (selection_->primaryCompIdx == ci && selection_->primaryElemIdx >= 0 &&
                         selection_->primaryElemIdx < static_cast<int>(elems.size()))
                            ? (selection_->primaryElemIdx + 1)
                            : static_cast<int>(elems.size());
  elems.insert(elems.begin() + insertIdx, std::move(el));
  selection_->selectSingleElement(ci, insertIdx);

  const QString typeName = QString::fromUtf8(iota::model::elementTypeToString(type).data(),
                                             iota::model::elementTypeToString(type).size());
  refreshFromModel(true);
  Q_EMIT selectionChanged();
  Q_EMIT documentMutated(QStringLiteral("Add Layer: ") + typeName, false, true);
}

void HierarchyPanel::actionAddComposition() {
  if (!project_ || !selection_) return;
  const int idx = iota::model::addComposition(*project_);
  selection_->selectComposition(idx);
  refreshFromModel(true);
  Q_EMIT selectionChanged();
  Q_EMIT documentMutated(QStringLiteral("Add Composition"), false, false);
}

void HierarchyPanel::actionDuplicateComposition(int compIdx) {
  if (!project_ || !selection_) return;
  const int idx = iota::model::duplicateComposition(*project_, compIdx);
  if (idx >= 0) {
    selection_->selectComposition(idx);
    refreshFromModel(true);
    Q_EMIT selectionChanged();
    Q_EMIT documentMutated(QStringLiteral("Duplicate Composition"), false, false);
  }
}

void HierarchyPanel::actionDeleteComposition(int compIdx) {
  if (!project_ || !selection_ || project_->compositions.size() <= 1) {
    Q_EMIT statusMessage(QStringLiteral("Cannot delete the last remaining composition."));
    return;
  }
  if (iota::model::deleteComposition(*project_, compIdx)) {
    selection_->clampToProject(*project_);
    refreshFromModel(true);
    Q_EMIT selectionChanged();
    Q_EMIT documentMutated(QStringLiteral("Delete Composition"), false, true);
  }
}

void HierarchyPanel::actionSetMainComposition(int compIdx) {
  if (!project_ || compIdx < 0 || compIdx >= static_cast<int>(project_->compositions.size())) return;
  iota::model::ensureCompositionIds(*project_);
  project_->metadata.mainCompositionId = project_->compositions[static_cast<size_t>(compIdx)].id;
  refreshFromModel(true);
  Q_EMIT documentMutated(QStringLiteral("Set Main Composition"), false, false);
}

void HierarchyPanel::actionToggleVisibleSelected() {
  if (!project_ || !selection_ || selection_->selectedElements.empty()) return;
  bool anyVisible = false;
  for (const auto& ref : selection_->selectedElements) {
    if (ref.compIdx >= 0 && ref.compIdx < static_cast<int>(project_->compositions.size())) {
      const auto& elems = project_->compositions[static_cast<size_t>(ref.compIdx)].elements;
      if (ref.elemIdx >= 0 && ref.elemIdx < static_cast<int>(elems.size())) {
        if (elems[static_cast<size_t>(ref.elemIdx)].props.getBool("visible", true)) {
          anyVisible = true;
          break;
        }
      }
    }
  }
  if (iota::model::setElementsVisible(*project_, selection_->selectedElements, !anyVisible)) {
    refreshFromModel(true);
    Q_EMIT documentMutated(anyVisible ? QStringLiteral("Hide Selected") : QStringLiteral("Show Selected"),
                           false, false);
  }
}

void HierarchyPanel::actionToggleLockSelected() {
  if (!project_ || !selection_ || selection_->selectedElements.empty()) return;
  bool anyUnlocked = false;
  for (const auto& ref : selection_->selectedElements) {
    if (ref.compIdx >= 0 && ref.compIdx < static_cast<int>(project_->compositions.size())) {
      const auto& elems = project_->compositions[static_cast<size_t>(ref.compIdx)].elements;
      if (ref.elemIdx >= 0 && ref.elemIdx < static_cast<int>(elems.size())) {
        if (!elems[static_cast<size_t>(ref.elemIdx)].props.getBool("locked", false)) {
          anyUnlocked = true;
          break;
        }
      }
    }
  }
  for (const auto& ref : selection_->selectedElements) {
    if (ref.compIdx >= 0 && ref.compIdx < static_cast<int>(project_->compositions.size())) {
      auto& elems = project_->compositions[static_cast<size_t>(ref.compIdx)].elements;
      if (ref.elemIdx >= 0 && ref.elemIdx < static_cast<int>(elems.size())) {
        elems[static_cast<size_t>(ref.elemIdx)].props.setBool("locked", anyUnlocked, "0_general", "b");
      }
    }
  }
  refreshFromModel(true);
  Q_EMIT documentMutated(anyUnlocked ? QStringLiteral("Lock Layer") : QStringLiteral("Unlock Layer"),
                         false, false);
}

void HierarchyPanel::actionSoloSelected() {
  if (!project_ || !selection_) return;
  int sameComp = -1;
  if (!selection_->allSelectedInSameComp(&sameComp) || sameComp < 0) return;
  std::vector<int> idxs;
  idxs.reserve(selection_->selectedElements.size());
  for (const auto& ref : selection_->selectedElements) {
    idxs.push_back(ref.elemIdx);
  }
  if (iota::model::soloElementsInComposition(*project_, sameComp, idxs)) {
    refreshFromModel(true);
    Q_EMIT documentMutated(QStringLiteral("Solo Layer"), false, false);
  }
}

void HierarchyPanel::showContextMenu(const QPoint& pos) {
  if (!project_ || !selection_) return;
  const QModelIndex idx = tree_->indexAt(pos);
  QMenu menu(this);

  auto* addMenu = menu.addMenu(QStringLiteral("Add Layer"));
  for (iota::model::ElementType type : iota::model::addableElementTypes()) {
    const std::string name(iota::model::elementTypeToString(type));
    auto* act = addMenu->addAction(QString::fromStdString(name));
    connect(act, &QAction::triggered, this, [this, type]() { actionAddLayer(type); });
  }
  menu.addSeparator();

  if (idx.isValid() && model_->isCompositionIndex(idx)) {
    const int ci = idx.row();
    auto* actMain = menu.addAction(QStringLiteral("Set as Main Composition"));
    connect(actMain, &QAction::triggered, this, [this, ci]() { actionSetMainComposition(ci); });
    auto* actDupComp = menu.addAction(QStringLiteral("Duplicate Composition"));
    connect(actDupComp, &QAction::triggered, this, [this, ci]() { actionDuplicateComposition(ci); });
    auto* actDelComp = menu.addAction(QStringLiteral("Delete Composition"));
    actDelComp->setEnabled(project_->compositions.size() > 1);
    connect(actDelComp, &QAction::triggered, this, [this, ci]() { actionDeleteComposition(ci); });
    menu.addSeparator();
  } else if (idx.isValid()) {
    auto emitCmd = [&](const char* label, std::string_view cmdId) {
      auto* a = menu.addAction(QString::fromUtf8(label));
      connect(a, &QAction::triggered, this, [this, cmdId]() {
        Q_EMIT requestEditCommand(QString::fromLatin1(cmdId.data(), static_cast<qsizetype>(cmdId.size())));
      });
    };
    using namespace iota::editor_core::cmd;
    emitCmd("Duplicate", kEditDuplicate);
    emitCmd("Copy", kEditCopy);
    emitCmd("Cut", kEditCut);
    emitCmd("Paste", kEditPaste);
    emitCmd("Delete", kEditDelete);
    menu.addSeparator();
    emitCmd("Pre-Compose", kEditPrecompose);
    emitCmd("Move Up", kEditNudgeUp);
    emitCmd("Move Down", kEditNudgeDown);
    menu.addSeparator();
    auto* actVis = menu.addAction(QStringLiteral("Toggle Visible"));
    connect(actVis, &QAction::triggered, this, [this]() { actionToggleVisibleSelected(); });
    auto* actLock = menu.addAction(QStringLiteral("Toggle Lock"));
    connect(actLock, &QAction::triggered, this, [this]() { actionToggleLockSelected(); });
    auto* actSolo = menu.addAction(QStringLiteral("Solo"));
    connect(actSolo, &QAction::triggered, this, [this]() { actionSoloSelected(); });
    menu.addSeparator();
  }

  auto* actAddComp = menu.addAction(QStringLiteral("Add Composition"));
  connect(actAddComp, &QAction::triggered, this, [this]() { actionAddComposition(); });

  menu.exec(tree_->viewport()->mapToGlobal(pos));
}

}  // namespace iota::studio_qt
