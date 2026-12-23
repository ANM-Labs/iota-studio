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

#include <QApplication>
#include <QCommandLineParser>
#include <iostream>

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName(QStringLiteral("ANM Labs"));
  QCoreApplication::setApplicationName(QStringLiteral("Iota Studio"));
  QCoreApplication::setApplicationVersion(QStringLiteral("2.8.0"));

  QCommandLineParser parser;
  parser.setApplicationDescription(QStringLiteral("Iota Studio (Qt 6 Shell)"));
  parser.addHelpOption();
  QCommandLineOption smokeOpt(QStringLiteral("smoke-test"), QStringLiteral("Run headless smoke test."));
  parser.addOption(smokeOpt);
  parser.process(app);

  iota::studio_qt::ThemeManager theme;
  theme.apply();

  if (parser.isSet(smokeOpt)) {
    theme.setColorSchemeMode(iota::studio_qt::ColorSchemeMode::IotaDark, false);
    theme.setColorSchemeMode(iota::studio_qt::ColorSchemeMode::IotaLight, false);
    theme.setWidgetStyleMode(iota::studio_qt::WidgetStyleMode::Fusion, false);
    theme.setColorSchemeMode(iota::studio_qt::ColorSchemeMode::FollowSystem, false);
    auto icon = iota::studio_qt::makeTintedIcon(theme, iota::studio_qt::IconId::Play);
    if (icon.pixmap(24, 24).isNull()) {
      std::cerr << "Failed to render tinted SVG icon\n";
      return 1;
    }
    std::cout << "iota_studio_qt smoke test passed (native=" << theme.nativeStyleName().toStdString()
              << ", active=" << theme.activeStyleName().toStdString() << ")\n";
    return 0;
  }

  return 0;
}
