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

#include "iota/editor_core/clipboard_service.hpp"

#include <QClipboard>
#include <QGuiApplication>
#include <QString>

#include <string>
#include <string_view>

namespace iota::studio_qt {

class QtSystemClipboard final : public iota::editor_core::ISystemClipboard {
 public:
  std::string readText() const override {
    if (const QClipboard* cb = QGuiApplication::clipboard()) {
      return cb->text().toStdString();
    }
    return {};
  }

  void writeText(std::string_view text) override {
    if (QClipboard* cb = QGuiApplication::clipboard()) {
      cb->setText(QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size())));
    }
  }
};

}  // namespace iota::studio_qt
