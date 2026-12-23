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

#include "code_editor_widget.hpp"

#include <QFontDatabase>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QTextBlock>
#include <QTextEdit>

namespace iota::studio_qt {

namespace {

QTextCharFormat makeFmt(const QColor& fg, bool bold = false, bool italic = false) {
  QTextCharFormat f;
  f.setForeground(fg);
  if (bold) f.setFontWeight(QFont::Bold);
  if (italic) f.setFontItalic(true);
  return f;
}

void addWordRules(std::vector<HighlightRule>& out, const QStringList& words, const QTextCharFormat& fmt) {
  for (const QString& w : words) {
    out.push_back({QRegularExpression(QStringLiteral("\\b%1\\b").arg(w)), fmt});
  }
}

}  // namespace

class LineNumberArea : public QWidget {
 public:
  explicit LineNumberArea(CodeEditorWidget* editor) : QWidget(editor), editor_(editor) {}
  QSize sizeHint() const override { return {editor_->lineNumberAreaWidth(), 0}; }

 protected:
  void paintEvent(QPaintEvent* event) override { editor_->lineNumberAreaPaintEvent(event); }

 private:
  CodeEditorWidget* editor_ = nullptr;
};

GlslHighlighter::GlslHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent),
      commentStart_(QStringLiteral("/\\*")),
      commentEnd_(QStringLiteral("\\*/")) {
  rebuildRules();
}

void GlslHighlighter::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  rebuildRules();
  rehighlight();
}

void GlslHighlighter::rebuildRules() {
  rules_.clear();
  const bool d = tokens_.isDark;
  const QColor kwCol = d ? QColor(202, 134, 248) : QColor(136, 40, 186);
  const QColor typeCol = d ? QColor(86, 182, 245) : QColor(16, 102, 178);
  const QColor iotaCol = d ? QColor(250, 188, 72) : QColor(186, 112, 8);
  const QColor fnCol = d ? QColor(98, 212, 152) : QColor(18, 132, 74);
  const QColor numCol = d ? QColor(245, 148, 92) : QColor(178, 78, 20);
  const QColor ppCol = d ? QColor(148, 162, 192) : QColor(90, 102, 128);
  commentFmt_ = makeFmt(d ? QColor(112, 124, 146) : QColor(118, 126, 142), false, true);

  addWordRules(rules_,
               {QStringLiteral("attribute"), QStringLiteral("const"), QStringLiteral("uniform"),
                QStringLiteral("varying"), QStringLiteral("in"), QStringLiteral("out"),
                QStringLiteral("inout"), QStringLiteral("layout"), QStringLiteral("precision"),
                QStringLiteral("highp"), QStringLiteral("mediump"), QStringLiteral("lowp"),
                QStringLiteral("if"), QStringLiteral("else"), QStringLiteral("for"),
                QStringLiteral("while"), QStringLiteral("do"), QStringLiteral("switch"),
                QStringLiteral("case"), QStringLiteral("default"), QStringLiteral("break"),
                QStringLiteral("continue"), QStringLiteral("return"), QStringLiteral("discard"),
                QStringLiteral("struct"), QStringLiteral("true"), QStringLiteral("false")},
               makeFmt(kwCol, true));

  addWordRules(rules_,
               {QStringLiteral("void"), QStringLiteral("bool"), QStringLiteral("int"),
                QStringLiteral("uint"), QStringLiteral("float"), QStringLiteral("double"),
                QStringLiteral("vec2"), QStringLiteral("vec3"), QStringLiteral("vec4"),
                QStringLiteral("ivec2"), QStringLiteral("ivec3"), QStringLiteral("ivec4"),
                QStringLiteral("mat2"), QStringLiteral("mat3"), QStringLiteral("mat4"),
                QStringLiteral("sampler2D"), QStringLiteral("samplerCube")},
               makeFmt(typeCol));

  addWordRules(rules_,
               {QStringLiteral("u_texture"), QStringLiteral("u_time"), QStringLiteral("u_resolution"),
                QStringLiteral("u_beat"), QStringLiteral("u_soundKeys"), QStringLiteral("u_hdrGain"),
                QStringLiteral("v_uv"), QStringLiteral("v_color"), QStringLiteral("iota_FragColor"),
                QStringLiteral("gl_FragColor"), QStringLiteral("gl_FragCoord")},
               makeFmt(iotaCol, true));

  addWordRules(rules_,
               {QStringLiteral("texture"), QStringLiteral("texture2D"), QStringLiteral("sin"),
                QStringLiteral("cos"), QStringLiteral("tan"), QStringLiteral("abs"),
                QStringLiteral("floor"), QStringLiteral("fract"), QStringLiteral("mod"),
                QStringLiteral("min"), QStringLiteral("max"), QStringLiteral("clamp"),
                QStringLiteral("mix"), QStringLiteral("step"), QStringLiteral("smoothstep"),
                QStringLiteral("length"), QStringLiteral("distance"), QStringLiteral("dot"),
                QStringLiteral("cross"), QStringLiteral("normalize"), QStringLiteral("pow"),
                QStringLiteral("sqrt"), QStringLiteral("exp"), QStringLiteral("log")},
               makeFmt(fnCol));

  rules_.push_back({QRegularExpression(QStringLiteral("\\b[0-9]+(\\.[0-9]+)?([eE][+-]?[0-9]+)?[fFuU]?\\b")),
                    makeFmt(numCol)});
  rules_.push_back({QRegularExpression(QStringLiteral("^\\s*#.*")), makeFmt(ppCol, true)});
  rules_.push_back({QRegularExpression(QStringLiteral("//[^\\n]*")), commentFmt_});
}

void GlslHighlighter::highlightBlock(const QString& text) {
  for (const auto& r : rules_) {
    auto it = r.pattern.globalMatch(text);
    while (it.hasNext()) {
      const auto m = it.next();
      setFormat(m.capturedStart(), m.capturedLength(), r.format);
    }
  }
  setCurrentBlockState(0);
  int startIdx = (previousBlockState() != 1) ? text.indexOf(commentStart_) : 0;
  while (startIdx >= 0) {
    const auto endMatch = commentEnd_.match(text, startIdx);
    const int endIdx = endMatch.hasMatch() ? endMatch.capturedStart() : -1;
    int len = 0;
    if (endIdx == -1) {
      setCurrentBlockState(1);
      len = text.length() - startIdx;
    } else {
      len = endIdx - startIdx + endMatch.capturedLength();
    }
    setFormat(startIdx, len, commentFmt_);
    startIdx = text.indexOf(commentStart_, startIdx + len);
  }
}

LuaHighlighter::LuaHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent),
      longCommentStart_(QStringLiteral("--\\[\\[")),
      longCommentEnd_(QStringLiteral("\\]\\]")) {
  rebuildRules();
}

void LuaHighlighter::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  rebuildRules();
  rehighlight();
}

void LuaHighlighter::rebuildRules() {
  rules_.clear();
  const bool d = tokens_.isDark;
  const QColor kwCol = d ? QColor(202, 134, 248) : QColor(136, 40, 186);
  const QColor iotaCol = d ? QColor(250, 188, 72) : QColor(186, 112, 8);
  const QColor fnCol = d ? QColor(98, 212, 152) : QColor(18, 132, 74);
  const QColor strCol = d ? QColor(235, 192, 112) : QColor(156, 108, 12);
  const QColor numCol = d ? QColor(245, 148, 92) : QColor(178, 78, 20);
  commentFmt_ = makeFmt(d ? QColor(112, 124, 146) : QColor(118, 126, 142), false, true);

  addWordRules(rules_,
               {QStringLiteral("and"), QStringLiteral("break"), QStringLiteral("do"),
                QStringLiteral("else"), QStringLiteral("elseif"), QStringLiteral("end"),
                QStringLiteral("false"), QStringLiteral("for"), QStringLiteral("function"),
                QStringLiteral("if"), QStringLiteral("in"), QStringLiteral("local"),
                QStringLiteral("nil"), QStringLiteral("not"), QStringLiteral("or"),
                QStringLiteral("repeat"), QStringLiteral("return"), QStringLiteral("then"),
                QStringLiteral("true"), QStringLiteral("until"), QStringLiteral("while")},
               makeFmt(kwCol, true));

  addWordRules(rules_,
               {QStringLiteral("audio"), QStringLiteral("project"), QStringLiteral("keyframes"),
                QStringLiteral("shader"), QStringLiteral("text"), QStringLiteral("on_frame"),
                QStringLiteral("log"), QStringLiteral("warn")},
               makeFmt(iotaCol, true));

  addWordRules(rules_,
               {QStringLiteral("print"), QStringLiteral("pairs"), QStringLiteral("ipairs"),
                QStringLiteral("tostring"), QStringLiteral("tonumber"), QStringLiteral("type"),
                QStringLiteral("math"), QStringLiteral("string"), QStringLiteral("table")},
               makeFmt(fnCol));

  rules_.push_back({QRegularExpression(QStringLiteral("\\b[0-9]+(\\.[0-9]+)?([eE][+-]?[0-9]+)?\\b")),
                    makeFmt(numCol)});
  rules_.push_back({QRegularExpression(QStringLiteral("\"([^\"\\\\]|\\\\.)*\"")), makeFmt(strCol)});
  rules_.push_back({QRegularExpression(QStringLiteral("'([^'\\\\]|\\\\.)*'")), makeFmt(strCol)});
  rules_.push_back({QRegularExpression(QStringLiteral("--[^\\n]*")), commentFmt_});
}

void LuaHighlighter::highlightBlock(const QString& text) {
  for (const auto& r : rules_) {
    auto it = r.pattern.globalMatch(text);
    while (it.hasNext()) {
      const auto m = it.next();
      setFormat(m.capturedStart(), m.capturedLength(), r.format);
    }
  }
  setCurrentBlockState(0);
  int startIdx = (previousBlockState() != 1) ? text.indexOf(longCommentStart_) : 0;
  while (startIdx >= 0) {
    const auto endMatch = longCommentEnd_.match(text, startIdx);
    const int endIdx = endMatch.hasMatch() ? endMatch.capturedStart() : -1;
    int len = 0;
    if (endIdx == -1) {
      setCurrentBlockState(1);
      len = text.length() - startIdx;
    } else {
      len = endIdx - startIdx + endMatch.capturedLength();
    }
    setFormat(startIdx, len, commentFmt_);
    startIdx = text.indexOf(longCommentStart_, startIdx + len);
  }
}

CodeEditorWidget::CodeEditorWidget(CodeLanguage lang, QWidget* parent)
    : QPlainTextEdit(parent), lang_(lang) {
  lineArea_ = new LineNumberArea(this);
  QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  mono.setPointSize(std::max(9, mono.pointSize()));
  setFont(mono);
  setLineWrapMode(QPlainTextEdit::NoWrap);
  setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 2.0);

  connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditorWidget::updateLineNumberAreaWidth);
  connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditorWidget::updateLineNumberArea);
  connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditorWidget::highlightExtraLines);

  setLanguage(lang_);
  setSurfaceTokens(tokens_);
  updateLineNumberAreaWidth(0);
  highlightExtraLines();
}

void CodeEditorWidget::setSurfaceTokens(const EditorSurfaceTokens& tokens) {
  tokens_ = tokens;
  QPalette pal = palette();
  pal.setColor(QPalette::Base, tokens_.canvasBg);
  pal.setColor(QPalette::Text, tokens_.textPrimary);
  pal.setColor(QPalette::Highlight, tokens_.accentMuted);
  pal.setColor(QPalette::HighlightedText, tokens_.textPrimary);
  setPalette(pal);

  if (auto* g = qobject_cast<GlslHighlighter*>(highlighter_)) {
    g->setSurfaceTokens(tokens_);
  } else if (auto* l = qobject_cast<LuaHighlighter*>(highlighter_)) {
    l->setSurfaceTokens(tokens_);
  }
  highlightExtraLines();
  if (lineArea_) lineArea_->update();
}

void CodeEditorWidget::setLanguage(CodeLanguage lang) {
  if (highlighter_) {
    delete highlighter_;
    highlighter_ = nullptr;
  }
  lang_ = lang;
  if (lang_ == CodeLanguage::Glsl) {
    auto* h = new GlslHighlighter(document());
    h->setSurfaceTokens(tokens_);
    highlighter_ = h;
  } else if (lang_ == CodeLanguage::Lua) {
    auto* h = new LuaHighlighter(document());
    h->setSurfaceTokens(tokens_);
    highlighter_ = h;
  }
}

void CodeEditorWidget::setErrorLine(int oneBasedLine) {
  errorLine_ = oneBasedLine;
  highlightExtraLines();
  if (lineArea_) lineArea_->update();
}

int CodeEditorWidget::lineNumberAreaWidth() const {
  int digits = 1;
  int maxLines = std::max(1, blockCount());
  while (maxLines >= 10) {
    maxLines /= 10;
    ++digits;
  }
  return 10 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * std::max(2, digits);
}

void CodeEditorWidget::updateLineNumberAreaWidth(int /*newBlockCount*/) {
  setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditorWidget::updateLineNumberArea(const QRect& rect, int dy) {
  if (dy != 0) {
    lineArea_->scroll(0, dy);
  } else {
    lineArea_->update(0, rect.y(), lineArea_->width(), rect.height());
  }
  if (rect.contains(viewport()->rect())) {
    updateLineNumberAreaWidth(0);
  }
}

void CodeEditorWidget::resizeEvent(QResizeEvent* event) {
  QPlainTextEdit::resizeEvent(event);
  const QRect cr = contentsRect();
  lineArea_->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditorWidget::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Tab && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
    insertPlainText(QStringLiteral("  "));
    return;
  }
  QPlainTextEdit::keyPressEvent(event);
}

void CodeEditorWidget::highlightExtraLines() {
  QList<QTextEdit::ExtraSelection> extra;
  if (!isReadOnly()) {
    QTextEdit::ExtraSelection cur;
    cur.format.setBackground(tokens_.panelElevatedBg);
    cur.format.setProperty(QTextFormat::FullWidthSelection, true);
    cur.cursor = textCursor();
    cur.cursor.clearSelection();
    extra.append(cur);
  }
  if (errorLine_ > 0) {
    const QTextBlock block = document()->findBlockByLineNumber(errorLine_ - 1);
    if (block.isValid()) {
      QTextEdit::ExtraSelection err;
      QColor bg = tokens_.danger;
      bg.setAlpha(tokens_.isDark ? 64 : 44);
      err.format.setBackground(bg);
      err.format.setProperty(QTextFormat::FullWidthSelection, true);
      err.cursor = QTextCursor(block);
      err.cursor.clearSelection();
      extra.append(err);
    }
  }
  setExtraSelections(extra);
}

void CodeEditorWidget::lineNumberAreaPaintEvent(QPaintEvent* event) {
  QPainter p(lineArea_);
  p.fillRect(event->rect(), tokens_.panelBg);
  p.setPen(tokens_.borderSubtle);
  p.drawLine(lineArea_->width() - 1, event->rect().top(), lineArea_->width() - 1, event->rect().bottom());

  QTextBlock block = firstVisibleBlock();
  int blockNum = block.blockNumber();
  int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
  int bottom = top + static_cast<int>(blockBoundingRect(block).height());

  while (block.isValid() && top <= event->rect().bottom()) {
    if (block.isVisible() && bottom >= event->rect().top()) {
      const int oneBased = blockNum + 1;
      p.setPen(oneBased == errorLine_ ? tokens_.danger : tokens_.textMuted);
      p.drawText(0, top, lineArea_->width() - 5, fontMetrics().height(),
                 Qt::AlignRight, QString::number(oneBased));
    }
    block = block.next();
    top = bottom;
    bottom = top + static_cast<int>(blockBoundingRect(block).height());
    ++blockNum;
  }
}

}  // namespace iota::studio_qt
