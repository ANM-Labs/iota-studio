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

#include "iota/editor_core/property_schema.hpp"
#include "iota/editor_core/selection_model.hpp"
#include "iota/model/scene.hpp"

#include <QString>
#include <QWidget>

#include <span>
#include <string>
#include <vector>

class QCheckBox;
class QLabel;
class QLineEdit;
class QScrollArea;
class QVBoxLayout;

namespace iota::studio_qt {

/// Schema-driven Inspector dock widget built over iota::editor_core::buildPropertySchema.
/// Supports all PropertyTypeTag editors, inline effect stacks, legacy upgrades, and quick presets.
class PropertyInspectorWidget : public QWidget {
  Q_OBJECT

 public:
  PropertyInspectorWidget(iota::model::Project* project,
                          iota::editor_core::ElementSelection* selection,
                          QWidget* parent = nullptr);

  void setProject(iota::model::Project* project);
  void setSurfaceTokens(const EditorSurfaceTokens& tokens);
  void setDiagnosticsText(const QString& html);
  void setCurrentLocalTime(double localSec, int targetFps) noexcept;
  void rebuild();

 Q_SIGNALS:
  void propertyModified(bool liveOnly,
                        const QString& undoLabel,
                        bool invalidateAssets,
                        bool resetSim);
  void requestOpenSoundKeys();

 private:
  QWidget* buildPropertyBagWidget(iota::model::PropertyBag& bag,
                                  iota::model::ElementType ownerType,
                                  QWidget* parent);
  QWidget* buildFieldEditor(iota::model::ElementType ownerType,
                            const std::string& key,
                            iota::model::PropertyEntry& entry,
                            const iota::model::ParsedTypeSpec& spec,
                            QWidget* parent,
                            int depth);
  QWidget* buildInlineEffectStack(const QString& title,
                                  std::vector<iota::model::Element>& fxList,
                                  QWidget* parent);
  void buildPresetRow(QVBoxLayout* layout,
                      std::span<const struct iota::editor_core::InspectorPresetInfo> presets,
                      bool isCompositionHdr,
                      QWidget* parent);
  void importAssetIntoEntry(iota::model::PropertyEntry& entry,
                            const QString& key,
                            bool shaderFilter);
  void autoKeyIfArmed(const std::string& key);

  iota::model::Project* project_ = nullptr;
  iota::editor_core::ElementSelection* selection_ = nullptr;
  EditorSurfaceTokens tokens_ = makeDarkSurfaceTokens();
  QString diagnosticsHtml_;
  double currentLocalTimeSec_ = 0.0;
  int targetFps_ = 60;
  bool allowAutoKey_ = false;
  int activeBagCompIdx_ = -1;
  int activeBagElemIdx_ = -1;

  QLineEdit* filterEdit_ = nullptr;
  QCheckBox* showHiddenCheck_ = nullptr;
  QScrollArea* scrollArea_ = nullptr;
  QWidget* contentRoot_ = nullptr;
  QLabel* diagLabel_ = nullptr;
};

}  // namespace iota::studio_qt
