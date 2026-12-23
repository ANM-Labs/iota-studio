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

#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QWidget>

#include <vector>

namespace iota::studio_qt {

class LineNumberArea;

enum class CodeLanguage : uint8_t {
  Plain = 0,
  Glsl = 1,
  Lua = 2,
};

struct HighlightRule {
  QRegularExpression pattern;
  QTextCharFormat format;
};

class GlslHighlighter : public QSyntaxHighlighter {
  Q_OBJECT

 public:
  explicit GlslHighlighter(QTextDocument* parent = nullptr);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);

 protected:
  void highlightBlock(const QString& text) override;

 private:
  void rebuildRules();

  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  std::vector<HighlightRule> rules_;
  QRegularExpression commentStart_;
  QRegularExpression commentEnd_;
  QTextCharFormat commentFmt_;
};

class LuaHighlighter : public QSyntaxHighlighter {
  Q_OBJECT

 public:
  explicit LuaHighlighter(QTextDocument* parent = nullptr);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);

 protected:
  void highlightBlock(const QString& text) override;

 private:
  void rebuildRules();

  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  std::vector<HighlightRule> rules_;
  QRegularExpression longCommentStart_;
  QRegularExpression longCommentEnd_;
  QTextCharFormat commentFmt_;
};

/// Monospace QPlainTextEdit with custom line-number gutter, current-line highlight,
/// optional error line highlight, and EditorSurfaceTokens-synced GLSL/Lua syntax highlighting.
class CodeEditorWidget : public QPlainTextEdit {
  Q_OBJECT

 public:
  explicit CodeEditorWidget(CodeLanguage lang = CodeLanguage::Plain, QWidget* parent = nullptr);

  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void setLanguage(CodeLanguage lang);
  void setErrorLine(int oneBasedLine);
  [[nodiscard]] int errorLine() const noexcept { return errorLine_; }
  [[nodiscard]] QSyntaxHighlighter* highlighter() const noexcept { return highlighter_; }

  [[nodiscard]] int lineNumberAreaWidth() const;
  void lineNumberAreaPaintEvent(QPaintEvent* event);

 protected:
  void resizeEvent(QResizeEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;

 private:
  void updateLineNumberAreaWidth(int newBlockCount);
  void highlightExtraLines();
  void updateLineNumberArea(const QRect& rect, int dy);

  CodeLanguage lang_ = CodeLanguage::Plain;
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  LineNumberArea* lineArea_ = nullptr;
  QSyntaxHighlighter* highlighter_ = nullptr;
  int errorLine_ = 0;
};

}  // namespace iota::studio_qt
