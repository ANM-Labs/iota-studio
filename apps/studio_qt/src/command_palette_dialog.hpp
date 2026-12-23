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

#include "iota/editor_core/command_registry.hpp"

#include <QDialog>
#include <QString>

#include <unordered_map>
#include <vector>

class QLineEdit;
class QListWidget;

namespace iota::studio_qt {

/// Modal quick-open Command Palette (Ctrl+K) driven by iota::editor_core::CommandRegistry.
class CommandPaletteDialog : public QDialog {
  Q_OBJECT

 public:
  CommandPaletteDialog(const iota::editor_core::CommandRegistry& registry,
                       const std::unordered_map<std::string, QString>& activeShortcuts,
                       QWidget* parent = nullptr);

  void setQuery(const QString& query);
  [[nodiscard]] int matchCount() const;
  [[nodiscard]] QString selectedCommandId() const;

 protected:
  bool eventFilter(QObject* obj, QEvent* event) override;

 private:
  void updateResults();
  void acceptCurrent();

  const iota::editor_core::CommandRegistry& registry_;
  const std::unordered_map<std::string, QString>& activeShortcuts_;
  std::vector<const iota::editor_core::CommandDescriptor*> matches_;
  QLineEdit* searchEdit_ = nullptr;
  QListWidget* listWidget_ = nullptr;
  QString chosenCommandId_;
};

}  // namespace iota::studio_qt
