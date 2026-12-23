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

#include "docs_widget.hpp"

#include "iota/model/property_docs.hpp"
#include "iota/model/scene.hpp"

#include <QLineEdit>
#include <QListWidget>
#include <QSplitter>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace iota::studio_qt {

namespace {

QString esc(std::string_view sv) {
  return QString::fromUtf8(sv.data(), static_cast<qsizetype>(sv.size())).toHtmlEscaped();
}

QString esc(const std::string& s) {
  return QString::fromStdString(s).toHtmlEscaped();
}

}  // namespace

DocsWidget::DocsWidget(QWidget* parent) : QWidget(parent) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(4, 4, 4, 4);
  root->setSpacing(4);

  searchEdit_ = new QLineEdit(this);
  searchEdit_->setPlaceholderText(QStringLiteral("Search elements, properties, signal modes, tokens..."));
  searchEdit_->setClearButtonEnabled(true);
  connect(searchEdit_, &QLineEdit::textChanged, this, &DocsWidget::applyFilter);
  root->addWidget(searchEdit_);

  auto* split = new QSplitter(Qt::Horizontal, this);
  listWidget_ = new QListWidget(split);
  listWidget_->setMinimumWidth(140);
  connect(listWidget_, &QListWidget::currentRowChanged, this, &DocsWidget::showPage);
  split->addWidget(listWidget_);

  browser_ = new QTextBrowser(split);
  browser_->setOpenExternalLinks(false);
  split->addWidget(browser_);
  split->setStretchFactor(0, 1);
  split->setStretchFactor(1, 2);
  root->addWidget(split, 1);

  buildPages();
  applyFilter();
  setSurfaceTokens(tokens_);
}

void DocsWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  if (browser_) {
    const QString css = QStringLiteral(
                            "body { background-color: %1; color: %2; font-size: 12px; }"
                            "h2 { color: %3; margin-bottom: 4px; }"
                            "h3 { color: %2; margin-top: 10px; margin-bottom: 4px; }"
                            "code { background-color: %4; padding: 1px 3px; }"
                            "table { border-collapse: collapse; width: 100%; }"
                            "th, td { border: 1px solid %5; padding: 4px 6px; text-align: left; }"
                            "th { background-color: %4; }")
                            .arg(tokens_.panelBg.name(),
                                 tokens_.textPrimary.name(),
                                 tokens_.accentPrimary.name(),
                                 tokens_.panelElevatedBg.name(),
                                 tokens_.borderSubtle.name());
    browser_->document()->setDefaultStyleSheet(css);
    showPage(listWidget_->currentRow());
  }
}

void DocsWidget::setFilter(const QString& query) {
  if (searchEdit_) searchEdit_->setText(query);
}

int DocsWidget::visibleEntryCount() const {
  return listWidget_ ? listWidget_->count() : 0;
}

QString DocsWidget::currentPageHtml() const {
  return browser_ ? browser_->toHtml() : QString{};
}

void DocsWidget::buildPages() {
  pages_.clear();

  // 1. Element & Composition docs
  for (const auto& ed : iota::model::allElementDocs()) {
    DocPage p;
    p.title = QString::fromUtf8(ed.displayName.data(), static_cast<qsizetype>(ed.displayName.size()));
    p.category = QString::fromUtf8(ed.category.data(), static_cast<qsizetype>(ed.category.size()));
    p.searchBlob = (p.title + QLatin1Char(' ') + p.category + QLatin1Char(' ') +
                    QString::fromUtf8(ed.overview.data(), static_cast<qsizetype>(ed.overview.size())))
                       .toLower();

    QString html;
    html += QStringLiteral("<h2>%1</h2>").arg(esc(ed.displayName));
    html += QStringLiteral("<p><i>%1</i></p>").arg(esc(ed.category));
    html += QStringLiteral("<p>%1</p>").arg(esc(ed.overview));
    if (!ed.tips.empty()) {
      html += QStringLiteral("<p><b>Tips:</b> %1</p>").arg(esc(ed.tips));
    }

    if (ed.type != iota::model::ElementType::Unknown && ed.type != iota::model::ElementType::Composition) {
      const auto defElem = iota::model::createDefaultElement(ed.type);
      if (!defElem.props.items().empty()) {
        html += QStringLiteral("<h3>Properties</h3><table><tr><th>Property</th><th>Key</th><th>Summary</th></tr>");
        for (const auto& item : defElem.props.items()) {
          const auto spec = iota::model::parseTypeTag(item.entry.typeTag);
          if (spec.tag == iota::model::PropertyTypeTag::HiddenInt) continue;
          const auto* pd = iota::model::findPropertyDoc(ed.type, item.key);
          const std::string disp = iota::model::formatPropertyDisplayName(ed.type, item.key);
          const std::string summary = pd ? std::string(pd->summary) : std::string("Element property.");
          html += QStringLiteral("<tr><td>%1</td><td><code>%2</code></td><td>%3</td></tr>")
                      .arg(esc(disp), esc(item.key), esc(summary));
          p.searchBlob += QLatin1Char(' ') + QString::fromStdString(disp).toLower() +
                          QLatin1Char(' ') + QString::fromStdString(item.key).toLower();
        }
        html += QStringLiteral("</table>");
      }
    }
    p.htmlBody = std::move(html);
    pages_.push_back(std::move(p));
  }

  // 2. Audio Signal Modes (MVar)
  {
    DocPage p;
    p.title = QStringLiteral("Audio Signal Modes (MVar)");
    p.category = QStringLiteral("Reference");
    p.searchBlob = QStringLiteral("audio signal modes mvar beat soundkeys spectrum rms");
    QString html = QStringLiteral("<h2>Audio Signal Modes (MVar)</h2><table><tr><th>Mode</th><th>Summary</th><th>Params</th></tr>");
    for (const auto& md : iota::model::allMVarModeDocs()) {
      html += QStringLiteral("<tr><td><code>%1</code><br>%2</td><td>%3</td><td>A: %4<br>B: %5</td></tr>")
                  .arg(esc(md.mode), esc(md.displayName), esc(md.summary), esc(md.paramA), esc(md.paramB));
      p.searchBlob += QLatin1Char(' ') + QString::fromUtf8(md.mode.data(), static_cast<qsizetype>(md.mode.size())).toLower();
    }
    html += QStringLiteral("</table>");
    p.htmlBody = std::move(html);
    pages_.push_back(std::move(p));
  }

  // 3. Dynamic Text Tokens
  {
    DocPage p;
    p.title = QStringLiteral("Dynamic Text Tokens");
    p.category = QStringLiteral("Reference");
    p.searchBlob = QStringLiteral("text tokens placeholders lyrics artist title bpm");
    QString html = QStringLiteral("<h2>Dynamic Text Tokens</h2><table><tr><th>Token</th><th>Description</th></tr>");
    for (const auto& td : iota::model::allTextTokenDocs()) {
      html += QStringLiteral("<tr><td><code>%1</code></td><td>%2</td></tr>").arg(esc(td.token), esc(td.summary));
      p.searchBlob += QLatin1Char(' ') + QString::fromUtf8(td.token.data(), static_cast<qsizetype>(td.token.size())).toLower();
    }
    html += QStringLiteral("</table>");
    p.htmlBody = std::move(html);
    pages_.push_back(std::move(p));
  }
}

void DocsWidget::applyFilter() {
  const QString q = searchEdit_ ? searchEdit_->text().trimmed().toLower() : QString{};
  filteredIndices_.clear();
  listWidget_->clear();
  for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
    if (q.isEmpty() || pages_[static_cast<size_t>(i)].searchBlob.contains(q)) {
      filteredIndices_.push_back(i);
      listWidget_->addItem(pages_[static_cast<size_t>(i)].title);
    }
  }
  if (!filteredIndices_.empty()) {
    listWidget_->setCurrentRow(0);
  } else {
    browser_->setHtml(QStringLiteral("<p><i>No matching documentation pages.</i></p>"));
  }
}

void DocsWidget::showPage(int row) {
  if (!browser_ || row < 0 || row >= static_cast<int>(filteredIndices_.size())) return;
  const int idx = filteredIndices_[static_cast<size_t>(row)];
  browser_->setHtml(pages_[static_cast<size_t>(idx)].htmlBody);
}

}  // namespace iota::studio_qt
