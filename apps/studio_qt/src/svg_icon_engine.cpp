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

#include "svg_icon_engine.hpp"

#include "theme_manager.hpp"

#include <QGuiApplication>
#include <QPainter>
#include <QPixmap>
#include <QString>
#include <QSvgRenderer>

namespace iota::studio_qt {

namespace {

QString svgBodyForIcon(IconId id) {
  switch (id) {
    case IconId::New:
      return QStringLiteral(
          "<path d='M6 2h8l4 4v14a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2z' fill='none' stroke='%1' stroke-width='1.8'/>"
          "<path d='M14 2v4h4M12 10v6M9 13h6' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round'/>");
    case IconId::Open:
      return QStringLiteral(
          "<path d='M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z' fill='none' stroke='%1' stroke-width='1.8' stroke-linejoin='round'/>");
    case IconId::Save:
      return QStringLiteral(
          "<path d='M5 3h11l4 4v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z' fill='none' stroke='%1' stroke-width='1.8'/>"
          "<path d='M7 3v5h8V3M7 21v-7h10v7' fill='none' stroke='%1' stroke-width='1.8'/>");
    case IconId::Undo:
      return QStringLiteral(
          "<path d='M9 14L4 9l5-5' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'/>"
          "<path d='M4 9h11a5 5 0 0 1 0 10h-2' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round'/>");
    case IconId::Redo:
      return QStringLiteral(
          "<path d='M15 14l5-5-5-5' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'/>"
          "<path d='M20 9H9a5 5 0 0 0 0 10h2' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round'/>");
    case IconId::Play:
      return QStringLiteral("<polygon points='7,5 19,12 7,19' fill='%1'/>");
    case IconId::Pause:
      return QStringLiteral("<rect x='6' y='5' width='4' height='14' rx='1' fill='%1'/><rect x='14' y='5' width='4' height='14' rx='1' fill='%1'/>");
    case IconId::Stop:
      return QStringLiteral("<rect x='6' y='6' width='12' height='12' rx='1.5' fill='%1'/>");
    case IconId::StepBack:
      return QStringLiteral("<rect x='6' y='5' width='2.5' height='14' rx='1' fill='%1'/><polygon points='18,5 9.5,12 18,19' fill='%1'/>");
    case IconId::StepForward:
      return QStringLiteral("<polygon points='6,5 14.5,12 6,19' fill='%1'/><rect x='15.5' y='5' width='2.5' height='14' rx='1' fill='%1'/>");
    case IconId::Lock:
      return QStringLiteral(
          "<rect x='5' y='11' width='14' height='10' rx='2' fill='none' stroke='%1' stroke-width='1.8'/>"
          "<path d='M8 11V7a4 4 0 0 1 8 0v4' fill='none' stroke='%1' stroke-width='1.8'/>");
    case IconId::Unlock:
      return QStringLiteral(
          "<rect x='5' y='11' width='14' height='10' rx='2' fill='none' stroke='%1' stroke-width='1.8'/>"
          "<path d='M8 11V7a4 4 0 0 1 7.5-1.9' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round'/>");
    case IconId::ResetSim:
      return QStringLiteral(
          "<path d='M20 11a8 8 0 1 0-2.3 5.7' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round'/>"
          "<path d='M20 5v6h-6' fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'/>");
    case IconId::Viewport:
      return QStringLiteral(
          "<rect x='3' y='5' width='18' height='14' rx='2' fill='none' stroke='%1' stroke-width='1.8'/>"
          "<path d='M3 9h18' fill='none' stroke='%1' stroke-width='1.6'/>");
    case IconId::Theme:
      return QStringLiteral(
          "<circle cx='12' cy='12' r='8' fill='none' stroke='%1' stroke-width='1.8'/>"
          "<path d='M12 4a8 8 0 0 1 0 16z' fill='%1'/>");
    case IconId::Layout:
      return QStringLiteral(
          "<rect x='3' y='4' width='18' height='16' rx='1.5' fill='none' stroke='%1' stroke-width='1.8'/>"
          "<path d='M9 4v16M9 14h12' fill='none' stroke='%1' stroke-width='1.6'/>");
  }
  return {};
}

}  // namespace

SvgIconEngine::SvgIconEngine(const ThemeManager* theme, IconId id)
    : theme_(theme), id_(id) {}

void SvgIconEngine::paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) {
  if (!painter || !rect.isValid()) return;
  QColor color(220, 224, 232);
  if (theme_) {
    const auto& t = theme_->tokens();
    if (mode == QIcon::Disabled) {
      color = t.textMuted;
    } else if (state == QIcon::On || mode == QIcon::Selected) {
      color = t.accentPrimary;
    } else {
      color = t.textPrimary;
    }
  }
  const QString svg = QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>%1</svg>")
                          .arg(svgBodyForIcon(id_).arg(color.name(QColor::HexRgb)));
  QSvgRenderer renderer(svg.toUtf8());
  renderer.setAspectRatioMode(Qt::KeepAspectRatio);
  renderer.render(painter, rect);
}

QPixmap SvgIconEngine::pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) {
  const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
  QPixmap pm(size * dpr);
  pm.setDevicePixelRatio(dpr);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing, true);
  paint(&p, QRect(QPoint(0, 0), size), mode, state);
  return pm;
}

QIconEngine* SvgIconEngine::clone() const {
  return new SvgIconEngine(theme_, id_);
}

QIcon makeTintedIcon(const ThemeManager& theme, IconId id) {
  return QIcon(new SvgIconEngine(&theme, id));
}

}  // namespace iota::studio_qt
