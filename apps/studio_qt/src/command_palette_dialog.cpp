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

#include "command_palette_dialog.hpp"

#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>

namespace iota::studio_qt {

CommandPaletteDialog::CommandPaletteDialog(
    const iota::editor_core::CommandRegistry& registry,
    const std::unordered_map<std::string, QString>& activeShortcuts,
    QWidget* parent)
    : QDialog(parent), registry_(registry), activeShortcuts_(activeShortcuts) {
  setWindowTitle(QStringLiteral("Command Palette"));
  setModal(true);
  resize(520, 360);

  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(8, 8, 8, 8);
  root->setSpacing(6);

  searchEdit_ = new QLineEdit(this);
  searchEdit_->setPlaceholderText(QStringLiteral("Type a command name or category..."));
  searchEdit_->setClearButtonEnabled(true);
  searchEdit_->installEventFilter(this);
  connect(searchEdit_, &QLineEdit::textChanged, this, [this]() { updateResults(); });
  root->addWidget(searchEdit_);

  listWidget_ = new QListWidget(this);
  listWidget_->setUniformItemSizes(true);
  connect(listWidget_, &QListWidget::itemActivated, this, [this]() { acceptCurrent(); });
  root->addWidget(listWidget_, 1);

  updateResults();
  searchEdit_->setFocus();
}

void CommandPaletteDialog::setQuery(const QString& query) {
  if (searchEdit_) searchEdit_->setText(query);
}

int CommandPaletteDialog::matchCount() const {
  return static_cast<int>(matches_.size());
}

QString CommandPaletteDialog::selectedCommandId() const {
  return chosenCommandId_;
}

bool CommandPaletteDialog::eventFilter(QObject* obj, QEvent* event) {
  if (obj == searchEdit_ && event->type() == QEvent::KeyPress) {
    auto* ke = static_cast<QKeyEvent*>(event);
    if (ke->key() == Qt::Key_Down && listWidget_->count() > 0) {
      const int next = std::min(listWidget_->count() - 1, listWidget_->currentRow() + 1);
      listWidget_->setCurrentRow(next);
      return true;
    }
    if (ke->key() == Qt::Key_Up && listWidget_->count() > 0) {
      const int prev = std::max(0, listWidget_->currentRow() - 1);
      listWidget_->setCurrentRow(prev);
      return true;
    }
    if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
      acceptCurrent();
      return true;
    }
    if (ke->key() == Qt::Key_Escape) {
      reject();
      return true;
    }
  }
  return QDialog::eventFilter(obj, event);
}

void CommandPaletteDialog::updateResults() {
  const std::string q = searchEdit_ ? searchEdit_->text().trimmed().toStdString() : std::string{};
  matches_ = registry_.search(q);
  listWidget_->clear();
  for (const auto* cmd : matches_) {
    if (!cmd) continue;
    QString shortcut = QString::fromStdString(cmd->defaultShortcut);
    if (const auto it = activeShortcuts_.find(cmd->id); it != activeShortcuts_.end()) {
      shortcut = it->second;
    }
    QString label = QStringLiteral("[%1]  %2")
                        .arg(QString::fromStdString(cmd->category),
                             QString::fromStdString(cmd->label));
    if (!shortcut.isEmpty()) {
      label += QStringLiteral("   (%1)").arg(shortcut);
    }
    auto* item = new QListWidgetItem(label, listWidget_);
    if (cmd->isEnabled && !cmd->isEnabled()) {
      item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
    }
  }
  if (listWidget_->count() > 0) {
    listWidget_->setCurrentRow(0);
  }
}

void CommandPaletteDialog::acceptCurrent() {
  const int row = listWidget_->currentRow();
  if (row < 0 || row >= static_cast<int>(matches_.size())) return;
  const auto* cmd = matches_[static_cast<size_t>(row)];
  if (!cmd) return;
  if (cmd->isEnabled && !cmd->isEnabled()) return;
  chosenCommandId_ = QString::fromStdString(cmd->id);
  accept();
}

}  // namespace iota::studio_qt
