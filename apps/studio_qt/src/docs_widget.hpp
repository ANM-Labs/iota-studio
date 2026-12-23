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

#include "theme_tokens.hpp"

#include <QString>
#include <QWidget>

#include <vector>

class QLineEdit;
class QListWidget;
class QTextBrowser;

namespace iota::studio_qt {

/// Searchable built-in documentation browser backed by libs/model/property_docs.hpp.
class DocsWidget : public QWidget {
  Q_OBJECT

 public:
  explicit DocsWidget(QWidget* parent = nullptr);

  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void setFilter(const QString& query);
  [[nodiscard]] int visibleEntryCount() const;
  [[nodiscard]] QString currentPageHtml() const;

 private:
  struct DocPage {
    QString title;
    QString category;
    QString searchBlob;
    QString htmlBody;
  };

  void buildPages();
  void applyFilter();
  void showPage(int row);

  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  std::vector<DocPage> pages_;
  std::vector<int> filteredIndices_;
  QLineEdit* searchEdit_ = nullptr;
  QListWidget* listWidget_ = nullptr;
  QTextBrowser* browser_ = nullptr;
};

}  // namespace iota::studio_qt
