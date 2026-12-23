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

#include "theme_manager.hpp"

#include <QApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace iota::studio_qt {

namespace {

constexpr const char* kSettingsOrg = "ANM Labs";
constexpr const char* kSettingsApp = "Iota Studio";
constexpr const char* kKeyColorMode = "appearance/colorSchemeMode";
constexpr const char* kKeyStyleMode = "appearance/widgetStyleMode";

}  // namespace

ThemeManager::ThemeManager(QObject* parent) : QObject(parent) {
  if (auto* st = QApplication::style()) {
    nativeStyleName_ = st->objectName();
  }
  if (qApp) {
    qApp->installEventFilter(this);
  }
  if (auto* hints = QGuiApplication::styleHints()) {
    connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
      if (!applying_ && colorMode_ == ColorSchemeMode::FollowSystem) {
        apply();
      }
    });
  }
}

ThemeManager::~ThemeManager() {
  if (qApp) {
    qApp->removeEventFilter(this);
  }
}

void ThemeManager::loadSettings() {
  QSettings settings(kSettingsOrg, kSettingsApp);
  const int cm = settings.value(kKeyColorMode, static_cast<int>(ColorSchemeMode::FollowSystem)).toInt();
  const int sm = settings.value(kKeyStyleMode, static_cast<int>(WidgetStyleMode::System)).toInt();
  if (cm >= static_cast<int>(ColorSchemeMode::FollowSystem) &&
      cm <= static_cast<int>(ColorSchemeMode::IotaLight)) {
    colorMode_ = static_cast<ColorSchemeMode>(cm);
  }
  if (sm >= static_cast<int>(WidgetStyleMode::System) &&
      sm <= static_cast<int>(WidgetStyleMode::Fusion)) {
    styleMode_ = static_cast<WidgetStyleMode>(sm);
  }
}

void ThemeManager::saveSettings() const {
  QSettings settings(kSettingsOrg, kSettingsApp);
  settings.setValue(kKeyColorMode, static_cast<int>(colorMode_));
  settings.setValue(kKeyStyleMode, static_cast<int>(styleMode_));
}

void ThemeManager::setColorSchemeMode(ColorSchemeMode mode, bool persist) {
  if (colorMode_ == mode) {
    return;
  }
  colorMode_ = mode;
  if (persist) {
    saveSettings();
  }
  apply();
}

void ThemeManager::setWidgetStyleMode(WidgetStyleMode mode, bool persist) {
  if (styleMode_ == mode) {
    return;
  }
  styleMode_ = mode;
  if (persist) {
    saveSettings();
  }
  apply();
}

QString ThemeManager::activeStyleName() const {
  if (auto* st = QApplication::style()) {
    return st->objectName();
  }
  return {};
}

bool ThemeManager::styleHonorsPaletteOverride(const QString& styleName) {
  const QString lower = styleName.toLower();
  return lower == "breeze" || lower == "darkly" || lower == "fusion" || lower == "windows11";
}

bool ThemeManager::resolveSystemIsDark() const {
  if (auto* hints = QGuiApplication::styleHints()) {
    const Qt::ColorScheme cs = hints->colorScheme();
    if (cs == Qt::ColorScheme::Dark) return true;
    if (cs == Qt::ColorScheme::Light) return false;
  }
  // Fallback for qt6ct / minimal compositors where colorScheme() returns Unknown.
  const QColor win = QApplication::palette().color(QPalette::Window);
  return win.lightness() < 128;
}

void ThemeManager::applyStyleByName(const QString& styleName) {
  if (styleName.isEmpty()) return;
  auto* current = QApplication::style();
  if (current && current->objectName().compare(styleName, Qt::CaseInsensitive) == 0) {
    return;
  }
  if (QStyle* next = QStyleFactory::create(styleName)) {
    QApplication::setStyle(next);
  }
}

void ThemeManager::apply() {
  if (applying_ || !qApp) {
    return;
  }
  applying_ = true;
  usingFallbackStyle_ = false;

  if (colorMode_ == ColorSchemeMode::FollowSystem) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (auto* hints = QGuiApplication::styleHints()) {
      hints->unsetColorScheme();
    }
#endif
    if (styleMode_ == WidgetStyleMode::Fusion) {
      applyStyleByName(QStringLiteral("Fusion"));
    } else if (!nativeStyleName_.isEmpty()) {
      applyStyleByName(nativeStyleName_);
    }
    // Leave platform palette untouched so KDE Breeze / desktop theme controls chrome live.
    QApplication::setPalette(QPalette());
    effectiveDark_ = resolveSystemIsDark();
  } else {
    const bool wantDark = (colorMode_ == ColorSchemeMode::IotaDark);
    const bool canKeepNative =
        (styleMode_ == WidgetStyleMode::System) && styleHonorsPaletteOverride(nativeStyleName_);
    if (styleMode_ == WidgetStyleMode::Fusion) {
      applyStyleByName(QStringLiteral("Fusion"));
    } else if (canKeepNative) {
      applyStyleByName(nativeStyleName_);
    } else {
      applyStyleByName(QStringLiteral("Fusion"));
      usingFallbackStyle_ = true;
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (auto* hints = QGuiApplication::styleHints()) {
      hints->setColorScheme(wantDark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    }
#endif
    QApplication::setPalette(wantDark ? makeIotaDarkPalette() : makeIotaLightPalette());
    effectiveDark_ = wantDark;
  }

  tokens_ = effectiveDark_ ? makeDarkSurfaceTokens() : makeLightSurfaceTokens();
  applying_ = false;
  Q_EMIT themeChanged(tokens_, effectiveDark_);
}

bool ThemeManager::eventFilter(QObject* watched, QEvent* event) {
  if (!applying_ && watched == qApp && colorMode_ == ColorSchemeMode::FollowSystem) {
    if (event->type() == QEvent::ApplicationPaletteChange ||
        event->type() == QEvent::ThemeChange) {
      const bool nowDark = resolveSystemIsDark();
      if (nowDark != effectiveDark_) {
        effectiveDark_ = nowDark;
        tokens_ = effectiveDark_ ? makeDarkSurfaceTokens() : makeLightSurfaceTokens();
        Q_EMIT themeChanged(tokens_, effectiveDark_);
      }
    }
  }
  return QObject::eventFilter(watched, event);
}

QPalette ThemeManager::makeIotaDarkPalette() {
  QPalette p;
  const QColor window(24, 26, 32);
  const QColor base(18, 20, 25);
  const QColor altBase(28, 31, 38);
  const QColor button(34, 38, 47);
  const QColor text(232, 236, 244);
  const QColor muted(124, 132, 150);
  const QColor accent(64, 156, 255);

  p.setColor(QPalette::Window, window);
  p.setColor(QPalette::WindowText, text);
  p.setColor(QPalette::Base, base);
  p.setColor(QPalette::AlternateBase, altBase);
  p.setColor(QPalette::ToolTipBase, QColor(36, 40, 50));
  p.setColor(QPalette::ToolTipText, text);
  p.setColor(QPalette::Text, text);
  p.setColor(QPalette::Button, button);
  p.setColor(QPalette::ButtonText, text);
  p.setColor(QPalette::BrightText, QColor(255, 255, 255));
  p.setColor(QPalette::Link, accent);
  p.setColor(QPalette::Highlight, accent);
  p.setColor(QPalette::HighlightedText, QColor(12, 14, 18));
  p.setColor(QPalette::PlaceholderText, muted);

  p.setColor(QPalette::Disabled, QPalette::Text, muted);
  p.setColor(QPalette::Disabled, QPalette::WindowText, muted);
  p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
  return p;
}

QPalette ThemeManager::makeIotaLightPalette() {
  QPalette p;
  const QColor window(242, 244, 248);
  const QColor base(252, 253, 255);
  const QColor altBase(234, 238, 245);
  const QColor button(232, 236, 244);
  const QColor text(28, 33, 44);
  const QColor muted(132, 140, 156);
  const QColor accent(24, 114, 224);

  p.setColor(QPalette::Window, window);
  p.setColor(QPalette::WindowText, text);
  p.setColor(QPalette::Base, base);
  p.setColor(QPalette::AlternateBase, altBase);
  p.setColor(QPalette::ToolTipBase, QColor(252, 253, 255));
  p.setColor(QPalette::ToolTipText, text);
  p.setColor(QPalette::Text, text);
  p.setColor(QPalette::Button, button);
  p.setColor(QPalette::ButtonText, text);
  p.setColor(QPalette::BrightText, QColor(255, 255, 255));
  p.setColor(QPalette::Link, accent);
  p.setColor(QPalette::Highlight, accent);
  p.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
  p.setColor(QPalette::PlaceholderText, muted);

  p.setColor(QPalette::Disabled, QPalette::Text, muted);
  p.setColor(QPalette::Disabled, QPalette::WindowText, muted);
  p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
  return p;
}

}  // namespace iota::studio_qt
