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

#include "iota/model/scene.hpp"
#include "iota/preset_io/project_manager.hpp"

#include <QDialog>

#include <filesystem>
#include <optional>
#include <vector>

class QLineEdit;
class QListWidget;
class QSpinBox;

namespace iota::studio_qt {

/// Project Manager dialog wrapping iota::preset_io::ProjectLibrary, built-in templates,
/// and bundled .iota starter templates.
class ProjectManagerDialog : public QDialog {
  Q_OBJECT

 public:
  explicit ProjectManagerDialog(iota::preset_io::ProjectLibrary& library, QWidget* parent = nullptr);

  [[nodiscard]] std::optional<std::filesystem::path> selectedOpenPath() const { return openPath_; }
  [[nodiscard]] std::optional<iota::model::Project> createdProject() const { return createdProject_; }

 private:
  void refreshRecentList();
  void acceptSelectedRecent();
  void acceptSelectedTemplate();

  iota::preset_io::ProjectLibrary& library_;
  std::vector<iota::preset_io::BundledTemplateInfo> bundledTemplates_;

  QListWidget* recentList_ = nullptr;
  QListWidget* templateList_ = nullptr;
  QLineEdit* nameEdit_ = nullptr;
  QSpinBox* widthSpin_ = nullptr;
  QSpinBox* heightSpin_ = nullptr;
  QSpinBox* fpsSpin_ = nullptr;

  std::optional<std::filesystem::path> openPath_;
  std::optional<iota::model::Project> createdProject_;
};

}  // namespace iota::studio_qt
