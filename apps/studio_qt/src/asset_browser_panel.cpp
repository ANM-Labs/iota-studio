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

#include "asset_browser_panel.hpp"

#include "iota/core/utf8_path.hpp"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace iota::studio_qt {

namespace {

constexpr int kThumbSize = 44;

std::vector<uint8_t> readAssetBytes(const std::filesystem::path& path) {
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) return {};
  const auto sz = ifs.tellg();
  if (sz <= 0) return {};
  std::vector<uint8_t> buf(static_cast<size_t>(sz));
  ifs.seekg(0);
  ifs.read(reinterpret_cast<char*>(buf.data()), sz);
  return buf;
}

QString assetCategory(const std::string& name) {
  const QString lower = QString::fromStdString(name).toLower();
  if (lower.endsWith(".png") || lower.endsWith(".jpg") || lower.endsWith(".jpeg") ||
      lower.endsWith(".bmp") || lower.endsWith(".webp") || lower.endsWith(".tga")) {
    return QStringLiteral("IMG");
  }
  if (lower.endsWith(".glsl") || lower.endsWith(".frag") || lower.endsWith(".vert") ||
      lower.endsWith(".fsh") || lower.endsWith(".vsh") || lower.endsWith(".fs") || lower.endsWith(".vs")) {
    return QStringLiteral("GLSL");
  }
  if (lower.endsWith(".obj") || lower.endsWith(".glb") || lower.endsWith(".gltf")) {
    return QStringLiteral("MESH");
  }
  return QStringLiteral("FILE");
}

QPixmap makeBadgePixmap(const QString& tag) {
  QPixmap pm(kThumbSize, kThumbSize);
  pm.fill(QColor(42, 46, 58));
  QPainter p(&pm);
  p.setPen(QColor(130, 148, 178));
  p.drawRect(0, 0, kThumbSize - 1, kThumbSize - 1);
  p.setPen(QColor(222, 230, 244));
  QFont f = p.font();
  f.setBold(true);
  f.setPointSize(8);
  p.setFont(f);
  p.drawText(pm.rect(), Qt::AlignCenter, tag);
  return pm;
}

}  // namespace

AssetBrowserPanel::AssetBrowserPanel(iota::model::Project* project,
                                     iota::editor_core::ElementSelection* selection,
                                     QWidget* parent)
    : QWidget(parent), project_(project), selection_(selection) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(4);

  auto* bar = new QHBoxLayout();
  bar->setSpacing(3);
  auto* btnImport = new QPushButton(QStringLiteral("+ Import"), this);
  connect(btnImport, &QPushButton::clicked, this, [this]() { actionImportAsset(); });
  bar->addWidget(btnImport);

  auto* btnAssign = new QPushButton(QStringLiteral("Assign"), this);
  btnAssign->setToolTip(QStringLiteral("Assign selected asset to the active layer"));
  connect(btnAssign, &QPushButton::clicked, this, [this]() { actionAssignToSelectedLayer(); });
  bar->addWidget(btnAssign);

  auto* btnClean = new QPushButton(QStringLiteral("Clean"), this);
  btnClean->setToolTip(QStringLiteral("Remove unused local assets"));
  connect(btnClean, &QPushButton::clicked, this, [this]() { actionCleanUnused(); });
  bar->addWidget(btnClean);
  root->addLayout(bar);

  filterEdit_ = new QLineEdit(this);
  filterEdit_->setPlaceholderText(QStringLiteral("Filter assets..."));
  filterEdit_->setClearButtonEnabled(true);
  connect(filterEdit_, &QLineEdit::textChanged, this, [this]() { refreshAssets(); });
  root->addWidget(filterEdit_);

  listWidget_ = new QListWidget(this);
  listWidget_->setIconSize(QSize(kThumbSize, kThumbSize));
  listWidget_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(listWidget_, &QListWidget::customContextMenuRequested, this, &AssetBrowserPanel::showContextMenu);
  connect(listWidget_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) {
    actionAssignToSelectedLayer();
  });
  root->addWidget(listWidget_, 1);
}

void AssetBrowserPanel::setProject(iota::model::Project* project) {
  project_ = project;
  thumbCache_.clear();
  refreshAssets();
}

QPixmap AssetBrowserPanel::thumbnailFor(const std::string& name, const iota::model::SharedBytes& bytes) {
  const QString cacheKey = QStringLiteral("%1#%2")
                               .arg(QString::fromStdString(name))
                               .arg(reinterpret_cast<quintptr>(bytes.sharedId()), 0, 16);
  const auto it = thumbCache_.constFind(cacheKey);
  if (it != thumbCache_.cend()) {
    return *it;
  }

  const QString cat = assetCategory(name);
  QPixmap pm;
  if (cat == QStringLiteral("IMG") && !bytes.empty()) {
    QImage img = QImage::fromData(bytes.data(), static_cast<int>(bytes.size()));
    if (!img.isNull()) {
      QImage scaled = img.scaled(kThumbSize, kThumbSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      pm = QPixmap(kThumbSize, kThumbSize);
      pm.fill(Qt::transparent);
      QPainter p(&pm);
      p.drawImage((kThumbSize - scaled.width()) / 2, (kThumbSize - scaled.height()) / 2, scaled);
    }
  }
  if (pm.isNull()) {
    pm = makeBadgePixmap(cat);
  }
  thumbCache_.insert(cacheKey, pm);
  return pm;
}

void AssetBrowserPanel::refreshAssets() {
  if (!listWidget_) return;
  const QString prev = selectedAssetName();
  listWidget_->clear();
  if (!project_) return;

  const QString filter = filterEdit_ ? filterEdit_->text().trimmed().toLower() : QString{};
  for (const auto& [name, bytes] : project_->localAssets) {
    const QString qName = QString::fromStdString(name);
    if (!filter.isEmpty() && !qName.toLower().contains(filter)) continue;

    const int refs = iota::model::countAssetReferences(*project_, "local:" + name);
    const double kb = static_cast<double>(bytes.size()) / 1024.0;
    auto* item = new QListWidgetItem(
        QIcon(thumbnailFor(name, bytes)),
        QStringLiteral("%1\n%2  |  %3 KB  |  %4 ref(s)")
            .arg(qName, assetCategory(name))
            .arg(kb, 0, 'f', 1)
            .arg(refs));
    item->setData(Qt::UserRole, qName);
    item->setToolTip(QStringLiteral("local:%1").arg(qName));
    listWidget_->addItem(item);
    if (qName == prev) {
      listWidget_->setCurrentItem(item);
    }
  }
}

QString AssetBrowserPanel::selectedAssetName() const {
  if (!listWidget_ || !listWidget_->currentItem()) return {};
  return listWidget_->currentItem()->data(Qt::UserRole).toString();
}

void AssetBrowserPanel::actionImportAsset() {
  if (!project_) return;
  const QStringList chosenList = QFileDialog::getOpenFileNames(
      this, QStringLiteral("Import Project Assets"), QString(),
      QStringLiteral("All Supported (*.png *.jpg *.jpeg *.bmp *.webp *.glsl *.frag *.vert *.obj *.glb *.gltf);;All Files (*)"));
  if (chosenList.isEmpty()) return;

  int imported = 0;
  for (const QString& chosen : chosenList) {
    const auto path = iota::core::pathFromUtf8(chosen.toStdString());
    auto bytes = readAssetBytes(path);
    if (bytes.empty()) continue;
    const std::string fname = iota::core::pathFilenameUtf8(path);
    project_->localAssets[fname] = std::move(bytes);
    ++imported;
  }
  if (imported > 0) {
    refreshAssets();
    Q_EMIT assetsChanged(QStringLiteral("Import %1 Asset(s)").arg(imported), true);
    Q_EMIT statusMessage(QStringLiteral("Imported %1 asset(s)").arg(imported));
  }
}

void AssetBrowserPanel::actionAssignToSelectedLayer() {
  if (!project_ || !selection_) return;
  const QString name = selectedAssetName();
  if (name.isEmpty()) return;
  const int ci = selection_->primaryCompIdx;
  const int ei = selection_->primaryElemIdx;
  if (ci < 0 || ci >= static_cast<int>(project_->compositions.size()) || ei < 0 ||
      ei >= static_cast<int>(project_->compositions[static_cast<size_t>(ci)].elements.size())) {
    Q_EMIT statusMessage(QStringLiteral("Select a layer in Hierarchy first to assign an asset."));
    return;
  }
  auto& el = project_->compositions[static_cast<size_t>(ci)].elements[static_cast<size_t>(ei)];
  const std::string uri = "local:" + name.toStdString();
  if (iota::model::assignAssetToElement(el, uri, false)) {
    refreshAssets();
    Q_EMIT assetsChanged(QStringLiteral("Assign Asset: ") + name, false);
    Q_EMIT statusMessage(QStringLiteral("Assigned local:%1 to %2")
                             .arg(name, QString::fromStdString(el.displayName)));
  } else {
    Q_EMIT statusMessage(QStringLiteral("Selected layer does not accept this asset URI."));
  }
}

void AssetBrowserPanel::actionRenameSelected() {
  if (!project_) return;
  const QString oldName = selectedAssetName();
  if (oldName.isEmpty()) return;
  bool ok = false;
  const QString newName = QInputDialog::getText(
      this, QStringLiteral("Rename Asset"), QStringLiteral("New filename:"),
      QLineEdit::Normal, oldName, &ok).trimmed();
  if (!ok || newName.isEmpty() || newName == oldName) return;
  if (iota::model::renameLocalAsset(*project_, oldName.toStdString(), newName.toStdString())) {
    thumbCache_.clear();
    refreshAssets();
    Q_EMIT assetsChanged(QStringLiteral("Rename Asset"), true);
  } else {
    Q_EMIT statusMessage(QStringLiteral("Rename failed (name may already exist)."));
  }
}

void AssetBrowserPanel::actionDeleteSelected() {
  if (!project_) return;
  const QString name = selectedAssetName();
  if (name.isEmpty()) return;
  if (project_->localAssets.erase(name.toStdString()) > 0) {
    thumbCache_.clear();
    refreshAssets();
    Q_EMIT assetsChanged(QStringLiteral("Delete Asset: ") + name, true);
  }
}

void AssetBrowserPanel::actionCleanUnused() {
  if (!project_) return;
  const int removed = iota::model::removeUnusedLocalAssets(*project_);
  if (removed > 0) {
    thumbCache_.clear();
    refreshAssets();
    Q_EMIT assetsChanged(QStringLiteral("Remove %1 Unused Asset(s)").arg(removed), true);
  }
  Q_EMIT statusMessage(removed > 0 ? QStringLiteral("Removed %1 unused asset(s).").arg(removed)
                                   : QStringLiteral("No unused assets found."));
}

void AssetBrowserPanel::showContextMenu(const QPoint& pos) {
  QMenu menu(this);
  auto* actImp = menu.addAction(QStringLiteral("Import Assets..."));
  connect(actImp, &QAction::triggered, this, [this]() { actionImportAsset(); });
  if (!selectedAssetName().isEmpty()) {
    menu.addSeparator();
    auto* actAssign = menu.addAction(QStringLiteral("Assign to Selected Layer"));
    connect(actAssign, &QAction::triggered, this, [this]() { actionAssignToSelectedLayer(); });
    auto* actRen = menu.addAction(QStringLiteral("Rename..."));
    connect(actRen, &QAction::triggered, this, [this]() { actionRenameSelected(); });
    auto* actDel = menu.addAction(QStringLiteral("Delete"));
    connect(actDel, &QAction::triggered, this, [this]() { actionDeleteSelected(); });
  }
  menu.addSeparator();
  auto* actClean = menu.addAction(QStringLiteral("Clean Unused Assets"));
  connect(actClean, &QAction::triggered, this, [this]() { actionCleanUnused(); });
  menu.exec(listWidget_->viewport()->mapToGlobal(pos));
}

}  // namespace iota::studio_qt
