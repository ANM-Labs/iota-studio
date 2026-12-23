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

#include "project_manager_dialog.hpp"

#include "iota/core/utf8_path.hpp"

#include <QCoreApplication>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace iota::studio_qt {

ProjectManagerDialog::ProjectManagerDialog(iota::preset_io::ProjectLibrary& library, QWidget* parent)
    : QDialog(parent), library_(library) {
  setWindowTitle(QStringLiteral("Project Manager"));
  resize(680, 460);

  const auto tplDir = iota::core::pathFromUtf8(
      (QCoreApplication::applicationDirPath() + QStringLiteral("/assets/templates")).toStdString());
  bundledTemplates_ = iota::preset_io::loadBundledTemplateManifest(tplDir, true);

  auto* root = new QVBoxLayout(this);
  auto* tabs = new QTabWidget(this);

  // Recent projects tab
  auto* recentTab = new QWidget(tabs);
  auto* recentV = new QVBoxLayout(recentTab);
  recentList_ = new QListWidget(recentTab);
  connect(recentList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) {
    acceptSelectedRecent();
  });
  recentV->addWidget(recentList_, 1);

  auto* recentBtns = new QHBoxLayout();
  auto* btnOpen = new QPushButton(QStringLiteral("Open Selected"), recentTab);
  connect(btnOpen, &QPushButton::clicked, this, [this]() { acceptSelectedRecent(); });
  recentBtns->addWidget(btnOpen);

  auto* btnBrowse = new QPushButton(QStringLiteral("Browse..."), recentTab);
  connect(btnBrowse, &QPushButton::clicked, this, [this]() {
    const QString chosen = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open Project"), QString(),
        QStringLiteral("Iota Projects (*.iota *.viz *.json);;All Files (*)"));
    if (!chosen.isEmpty()) {
      openPath_ = iota::core::pathFromUtf8(chosen.toStdString());
      accept();
    }
  });
  recentBtns->addWidget(btnBrowse);

  auto* btnRemove = new QPushButton(QStringLiteral("Remove"), recentTab);
  connect(btnRemove, &QPushButton::clicked, this, [this]() {
    if (auto* it = recentList_->currentItem()) {
      library_.removeEntry(it->data(Qt::UserRole).toString().toStdString());
      library_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
      refreshRecentList();
    }
  });
  recentBtns->addWidget(btnRemove);

  auto* btnPrune = new QPushButton(QStringLiteral("Prune Missing"), recentTab);
  connect(btnPrune, &QPushButton::clicked, this, [this]() {
    library_.pruneMissing();
    library_.save(iota::preset_io::ProjectLibrary::defaultRegistryPath());
    refreshRecentList();
  });
  recentBtns->addWidget(btnPrune);
  recentBtns->addStretch(1);
  recentV->addLayout(recentBtns);
  tabs->addTab(recentTab, QStringLiteral("Recent Projects"));

  // New from Template tab
  auto* tplTab = new QWidget(tabs);
  auto* tplV = new QVBoxLayout(tplTab);
  templateList_ = new QListWidget(tplTab);
  const auto& builtins = iota::preset_io::projectTemplates();
  for (size_t i = 0; i < builtins.size(); ++i) {
    auto* item = new QListWidgetItem(
        QStringLiteral("%1\n%2").arg(QString::fromUtf8(builtins[i].title),
                                     QString::fromUtf8(builtins[i].description)));
    item->setData(Qt::UserRole, static_cast<int>(i));
    item->setData(Qt::UserRole + 1, false);  // built-in
    templateList_->addItem(item);
  }
  for (size_t i = 0; i < bundledTemplates_.size(); ++i) {
    const auto& bt = bundledTemplates_[i];
    auto* item = new QListWidgetItem(
        QStringLiteral("[Bundled] %1\n%2").arg(QString::fromStdString(bt.title),
                                               QString::fromStdString(bt.description)));
    item->setData(Qt::UserRole, static_cast<int>(i));
    item->setData(Qt::UserRole + 1, true);
    templateList_->addItem(item);
  }
  if (templateList_->count() > 0) templateList_->setCurrentRow(0);
  connect(templateList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) {
    acceptSelectedTemplate();
  });
  tplV->addWidget(templateList_, 1);

  auto* form = new QFormLayout();
  nameEdit_ = new QLineEdit(QStringLiteral("Untitled Project"), tplTab);
  widthSpin_ = new QSpinBox(tplTab);
  widthSpin_->setRange(64, 4096);
  widthSpin_->setValue(1920);
  heightSpin_ = new QSpinBox(tplTab);
  heightSpin_->setRange(64, 4096);
  heightSpin_->setValue(1080);
  fpsSpin_ = new QSpinBox(tplTab);
  fpsSpin_->setRange(15, 120);
  fpsSpin_->setValue(60);

  auto* dimRow = new QHBoxLayout();
  dimRow->addWidget(widthSpin_);
  dimRow->addWidget(heightSpin_);
  dimRow->addWidget(fpsSpin_);
  form->addRow(QStringLiteral("Project Name"), nameEdit_);
  form->addRow(QStringLiteral("W / H / FPS"), dimRow);
  tplV->addLayout(form);

  auto* createBtn = new QPushButton(QStringLiteral("Create Project"), tplTab);
  connect(createBtn, &QPushButton::clicked, this, [this]() { acceptSelectedTemplate(); });
  tplV->addWidget(createBtn, 0, Qt::AlignRight);
  tabs->addTab(tplTab, QStringLiteral("New from Template"));

  root->addWidget(tabs, 1);

  auto* closeBtn = new QPushButton(QStringLiteral("Close"), this);
  connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
  root->addWidget(closeBtn, 0, Qt::AlignRight);

  refreshRecentList();
}

void ProjectManagerDialog::refreshRecentList() {
  recentList_->clear();
  for (const auto& entry : library_.entries()) {
    auto* item = new QListWidgetItem(
        QStringLiteral("%1  (%2 comps, %3 assets)\n%4")
            .arg(QString::fromStdString(entry.name))
            .arg(entry.compositionCount)
            .arg(entry.assetCount)
            .arg(QString::fromStdString(entry.path)));
    item->setData(Qt::UserRole, QString::fromStdString(entry.path));
    recentList_->addItem(item);
  }
}

void ProjectManagerDialog::acceptSelectedRecent() {
  if (auto* it = recentList_->currentItem()) {
    openPath_ = iota::core::pathFromUtf8(it->data(Qt::UserRole).toString().toStdString());
    accept();
  }
}

void ProjectManagerDialog::acceptSelectedTemplate() {
  auto* it = templateList_->currentItem();
  if (!it) return;
  const int idx = it->data(Qt::UserRole).toInt();
  const bool isBundled = it->data(Qt::UserRole + 1).toBool();
  const std::string name = nameEdit_->text().trimmed().toStdString();
  const int w = widthSpin_->value();
  const int h = heightSpin_->value();
  const int fps = fpsSpin_->value();

  if (isBundled) {
    if (idx < 0 || idx >= static_cast<int>(bundledTemplates_.size())) return;
    std::string err;
    auto proj = iota::preset_io::loadProjectFromBundledTemplate(
        bundledTemplates_[static_cast<size_t>(idx)], name, w, h, fps, &err);
    if (!proj) {
      QMessageBox::warning(this, QStringLiteral("Template Load Failed"), QString::fromStdString(err));
      return;
    }
    createdProject_ = std::move(*proj);
  } else {
    const auto& builtins = iota::preset_io::projectTemplates();
    if (idx < 0 || idx >= static_cast<int>(builtins.size())) return;
    createdProject_ = iota::preset_io::createProjectFromTemplate(
        builtins[static_cast<size_t>(idx)].kind, name, w, h, fps);
  }
  accept();
}

}  // namespace iota::studio_qt
