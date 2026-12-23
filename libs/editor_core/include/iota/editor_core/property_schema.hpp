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

#include "iota/model/measured_var.hpp"
#include "iota/model/scene.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace iota::editor_core {

struct PropertySchemaOptions {
  bool showHiddenProperties = false;
  std::string_view filter;
};

struct PropertyFieldDesc {
  std::string key;
  iota::model::PropertyEntry* entry = nullptr;
  iota::model::ParsedTypeSpec typeSpec;
  std::string displayName;
};

struct PropertyGroupDesc {
  std::string tag;
  std::string displayName;
  std::string summary;
  std::vector<PropertyFieldDesc> fields;
};

/// Returns true when `entry` (or any child) matches the case-insensitive ASCII `filter`
/// across raw key, display name, and property doc summary/usage.
[[nodiscard]] bool propertyEntryMatchesFilter(iota::model::ElementType ownerType,
                                              std::string_view key,
                                              const iota::model::PropertyEntry& entry,
                                              std::string_view filter);

/// Filters, groups, and stably sorts a `PropertyBag` into UI-agnostic inspector groups.
[[nodiscard]] std::vector<PropertyGroupDesc> buildPropertySchema(
    iota::model::PropertyBag& bag,
    iota::model::ElementType ownerType,
    const PropertySchemaOptions& options = {});

// --- Inline effect stack operations ---

/// Creates a default inline effect with a fresh element ID, configures default targeting
/// (`sourceCompositionIndex=0` for BlurEffect, `TargetImage="composition:0"` otherwise,
/// and `blendMode="Opaque"` for MirrorEffect), and appends it to `fxList`.
iota::model::Element* addInlineEffect(iota::model::Project& project,
                                      std::vector<iota::model::Element>& fxList,
                                      iota::model::ElementType fxType);

bool removeInlineEffect(std::vector<iota::model::Element>& fxList, int index);
bool moveInlineEffect(std::vector<iota::model::Element>& fxList, int fromIndex, int toIndex);
bool setInlineEffectEnabled(std::vector<iota::model::Element>& fxList, int index, bool enabled);

// --- Legacy property upgrade helpers ---

[[nodiscard]] bool needsAudioProviderTemporalUpgrade(const iota::model::Element& el);
void upgradeAudioProviderTemporal(iota::model::Element& el);

[[nodiscard]] bool needsAudioProviderFreqSmoothUpgrade(const iota::model::Element& el);
void upgradeAudioProviderFreqSmooth(iota::model::Element& el);

[[nodiscard]] bool needsBarsCurveHdrUpgrade(const iota::model::Element& el);
void upgradeBarsCurveHdr(iota::model::Element& el);

[[nodiscard]] bool needsParticlesParticular3DUpgrade(const iota::model::Element& el);
void upgradeParticlesParticular3D(iota::model::Element& el);

[[nodiscard]] bool needsBlurAdvancedUpgrade(const iota::model::Element& el);
void upgradeBlurAdvanced(iota::model::Element& el);

[[nodiscard]] bool needsMotionBlurAdvancedUpgrade(const iota::model::Element& el);
void upgradeMotionBlurAdvanced(iota::model::Element& el);

[[nodiscard]] bool needsTextTypographyUpgrade(const iota::model::Element& el);
void upgradeTextTypography(iota::model::Element& el);

[[nodiscard]] bool needsCompositionHdrUpgrade(const iota::model::Composition& comp);
void upgradeCompositionHdr(iota::model::Composition& comp);

// --- Data-driven Inspector quick-preset catalog ---

struct InspectorPresetInfo {
  std::string_view id;
  std::string_view label;
  std::string_view editLabelPrefix;
  bool requiresSimReset = false;
};

[[nodiscard]] std::span<const InspectorPresetInfo> elementInspectorPresets(
    iota::model::ElementType type) noexcept;

/// Applies an element preset matched by canonical `id` or display `label`.
/// Sets `*outRequiresSimReset` when provided. Returns false if the preset is unknown for `el.type`.
bool applyElementInspectorPreset(iota::model::Element& el,
                                 std::string_view presetIdOrLabel,
                                 bool* outRequiresSimReset = nullptr);

[[nodiscard]] std::span<const InspectorPresetInfo> compositionHdrPresets() noexcept;

/// Applies a Composition HDR preset matched by canonical `id` or display `label`.
bool applyCompositionHdrPreset(iota::model::Composition& comp,
                               std::string_view presetIdOrLabel);

}  // namespace iota::editor_core
