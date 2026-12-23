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

#include <QObject>
#include <QPalette>
#include <QString>

namespace iota::studio_qt {

/// Manages the three decoupled styling layers for Iota Studio Qt:
///   1. Widget style (native system QStyle by default; optional Fusion override/fallback)
///   2. Color scheme (Follow System / Iota Dark / Iota Light)
///   3. Editor surface design tokens (QPainter-drawn creative UI)
class ThemeManager : public QObject {
  Q_OBJECT

 public:
  explicit ThemeManager(QObject* parent = nullptr);
  ~ThemeManager() override;

  void loadSettings();
  void saveSettings() const;

  void setColorSchemeMode(ColorSchemeMode mode, bool persist = true);
  void setWidgetStyleMode(WidgetStyleMode mode, bool persist = true);
  void apply();

  [[nodiscard]] ColorSchemeMode colorSchemeMode() const noexcept { return colorMode_; }
  [[nodiscard]] WidgetStyleMode widgetStyleMode() const noexcept { return styleMode_; }
  [[nodiscard]] bool isDark() const noexcept { return effectiveDark_; }
  [[nodiscard]] const EditorSurfaceTokens& tokens() const noexcept { return tokens_; }

  [[nodiscard]] QString nativeStyleName() const { return nativeStyleName_; }
  [[nodiscard]] QString activeStyleName() const;
  [[nodiscard]] bool usingFallbackStyle() const noexcept { return usingFallbackStyle_; }

  [[nodiscard]] static bool styleHonorsPaletteOverride(const QString& styleName);

 Q_SIGNALS:
  void themeChanged(const iota::studio_qt::EditorSurfaceTokens& tokens, bool isDark);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  [[nodiscard]] bool resolveSystemIsDark() const;
  [[nodiscard]] static QPalette makeIotaDarkPalette();
  [[nodiscard]] static QPalette makeIotaLightPalette();
  void applyStyleByName(const QString& styleName);

  QString nativeStyleName_;
  ColorSchemeMode colorMode_ = ColorSchemeMode::FollowSystem;
  WidgetStyleMode styleMode_ = WidgetStyleMode::System;
  bool effectiveDark_ = true;
  bool usingFallbackStyle_ = false;
  bool applying_ = false;
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
};

}  // namespace iota::studio_qt
