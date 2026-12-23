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

#include "iota/editor_core/property_schema.hpp"

#include "iota/model/hierarchy_ops.hpp"
#include "iota/model/property_docs.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <utility>

namespace iota::editor_core {

namespace {

bool containsIgnoreCase(std::string_view haystack, std::string_view needle) noexcept {
  if (needle.empty()) return true;
  if (haystack.size() < needle.size()) return false;
  for (size_t i = 0; i <= haystack.size() - needle.size(); ++i) {
    bool match = true;
    for (size_t j = 0; j < needle.size(); ++j) {
      if (std::tolower(static_cast<unsigned char>(haystack[i + j])) !=
          std::tolower(static_cast<unsigned char>(needle[j]))) {
        match = false;
        break;
      }
    }
    if (match) return true;
  }
  return false;
}

bool matchesPreset(const InspectorPresetInfo& info, std::string_view idOrLabel) noexcept {
  return idOrLabel == info.id || idOrLabel == info.label;
}

constexpr std::array<InspectorPresetInfo, 6> kParticlePresets{{
    {"bass_nation", "BassNation", "Apply Particle Preset: ", true},
    {"3d_bokeh", "3D Bokeh", "Apply Particle Preset: ", true},
    {"audio_sparks", "Audio Sparks", "Apply Particle Preset: ", true},
    {"curl_smoke", "Curl Smoke", "Apply Particle Preset: ", true},
    {"aux_trails", "Aux Trails", "Apply Particle Preset: ", true},
    {"layer_emit", "Layer Emit", "Apply Particle Preset: ", true},
}};

constexpr std::array<InspectorPresetInfo, 4> kTextPresets{{
    {"clean_title", "Clean Title", "Apply Text Preset: ", false},
    {"neon_glow", "Neon Glow", "Apply Text Preset: ", false},
    {"bold_outline", "Bold Outline", "Apply Text Preset: ", false},
    {"cinema_wide", "Cinema Wide", "Apply Text Preset: ", false},
}};

constexpr std::array<InspectorPresetInfo, 7> kShakePresets{{
    {"cinematic_ambient", "Cinematic Ambient", "Apply Shake Preset: ", false},
    {"handheld_drift", "Handheld Drift", "Apply Shake Preset: ", false},
    {"bass_impact", "Bass Impact", "Apply Shake Preset: ", false},
    {"twitchy_burst", "Twitchy Burst", "Apply Shake Preset: ", false},
    {"jumpy_strobe", "Jumpy Strobe", "Apply Shake Preset: ", false},
    {"z_pump_bounce", "Z-Pump Bounce", "Apply Shake Preset: ", false},
    {"rgb_glitch_twitch", "RGB Glitch Twitch", "Apply Shake Preset: ", false},
}};

constexpr std::array<InspectorPresetInfo, 7> kTwitchPresets{{
    {"r1_smooth_slide_up", "R1 Smooth Slide Up", "Apply Twitch Preset: ", false},
    {"multi_band", "Multi-Band (R1/R2/R3)", "Apply Twitch Preset: ", false},
    {"soundkeys_bass_glitch", "SoundKeys Bass Glitch", "Apply Twitch Preset: ", false},
    {"strobe_impact", "Strobe Impact", "Apply Twitch Preset: ", false},
    {"cyberpunk_slice", "Cyberpunk Slice", "Apply Twitch Preset: ", false},
    {"vhs_slip", "VHS Slip", "Apply Twitch Preset: ", false},
    {"subtle_kinetic", "Subtle Kinetic", "Apply Twitch Preset: ", false},
}};

constexpr std::array<InspectorPresetInfo, 5> kCompositionHdrPresets{{
    {"clean_sdr", "Clean SDR", "Apply HDR Preset: ", false},
    {"aces_cinema", "ACES Cinema", "Apply HDR Preset: ", false},
    {"agx_neon", "AgX Neon", "Apply HDR Preset: ", false},
    {"anamorphic_flare", "Anamorphic Flare", "Apply HDR Preset: ", false},
    {"audio_pulse_bloom", "Audio Pulse Bloom", "Apply HDR Preset: ", false},
}};

void resetShakeToNeutral(iota::model::Element& el) {
  const auto defShake = iota::model::createDefaultElement(iota::model::ElementType::ShakeEffect);
  auto& items = el.props.items();
  auto isMotionOrChannelGroup = [](const std::string& g) {
    return g.rfind("2_", 0) == 0 || g.rfind("3_", 0) == 0 ||
           g.rfind("4_", 0) == 0 || g.rfind("5_", 0) == 0;
  };
  items.erase(std::remove_if(items.begin(), items.end(),
                             [&](const auto& it) {
                               return isMotionOrChannelGroup(it.entry.groupTag);
                             }),
              items.end());
  for (const auto& defItem : defShake.props.items()) {
    if (isMotionOrChannelGroup(defItem.entry.groupTag) || !el.props.contains(defItem.key)) {
      if (!el.props.contains(defItem.key)) {
        items.push_back(defItem);
      }
    }
  }
}

void resetTwitchToNeutral(iota::model::Element& el) {
  const auto defTwitch = iota::model::createDefaultElement(iota::model::ElementType::TwitchEffect);
  auto& items = el.props.items();
  auto isTwitchGroup = [](const std::string& g) {
    return g.rfind("2_", 0) == 0 || g.rfind("3_", 0) == 0 ||
           g.rfind("4_", 0) == 0 || g.rfind("5_", 0) == 0 ||
           g.rfind("6_", 0) == 0;
  };
  items.erase(std::remove_if(items.begin(), items.end(),
                             [&](const auto& it) { return isTwitchGroup(it.entry.groupTag); }),
              items.end());
  for (const auto& defItem : defTwitch.props.items()) {
    if (isTwitchGroup(defItem.entry.groupTag) || !el.props.contains(defItem.key)) {
      if (!el.props.contains(defItem.key)) {
        items.push_back(defItem);
      }
    }
  }
}

bool applyParticlePreset(iota::model::Element& el, std::string_view presetIdOrLabel) {
  if (matchesPreset(kParticlePresets[0], presetIdOrLabel)) {
    upgradeParticlesParticular3D(el);
    el.props.setString("particleShape", "GlowSphere",
                       "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
    el.props.setFloat("feather", 0.80f, 0.0f, 1.0f, "appearance");
    el.props.setFloat("glowSize", 3.2f, 1.0f, 6.0f, "appearance");
    el.props.setFloat("glowOpacity", 0.42f, 0.0f, 1.0f, "appearance");
    el.props.setFloat("glowFeather", 1.0f, 0.0f, 1.0f, "appearance");
    el.props.setString("blendMode", "Screen", "_child Alpha PreMulAlpha Screen Add AddAlpha", "0_general");
    el.props.setVec2("position", {0.5f, 0.5f}, -1.0f, 1.0f, "0_general");
    el.props.setBool("scaleIsUniform", false, "0_general");
    el.props.setVec2("scale", {0.46f, 0.10f}, 0.0f, 4.0f, "0_general");
    auto& sa = el.props.getOrAdd("SpawnArea");
    sa.value = std::string("Box3D");
    sa.getOrAddChild("vectorRelativeToCenter").value = static_cast<int64_t>(1);
    sa.getOrAddChild("useRandomVectorInstead").value = static_cast<int64_t>(0);
    el.props.setInt("CountLimit", 2500, 1, 50000, "1_overall");
    el.props.setFloat("particlesPerSec", 80.0f, 0.0f, 5000.0f, "1_overall");
    el.props.setMVar("measureEmitRate",
                     iota::model::MVariableFloat{{{"Constant", 1.0f, 0.0f}, {"SoundKeys1", 1.417f, 0.0f}}},
                     "mvarf 0.0 5.0",
                     "1_overall");
    el.props.setMVar("measurePhysicsTime",
                     iota::model::MVariableFloat{{{"Constant", 1.0f, 0.0f}, {"SoundKeys1", 20.0f, 0.0f}}},
                     "mvarf 0.0 25.0",
                     "behaviour");
    el.props.setMVar("MeasureOverallSpeed",
                     iota::model::MVariableFloat{{{"Nothing", 0.0f, 0.0f}}},
                     "_child Nothing Beat TotalTime TrackPosition SoundKeys1 SoundKeys2 SoundKeys3",
                     "behaviour");
    el.props.setFloat("emitterSizeZ", 1000.0f, 0.0f, 4000.0f, "1_overall");
    el.props.setFloat("preRunSec", 3.0f, 0.0f, 10.0f, "1_overall");
    el.props.setBool("mirrorX", true, "1_overall");
    el.props.setBool("mirrorY", false, "1_overall");
    el.props.setFloat("Speed", 240.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("speedRandom", 110.0f, 0.0f, 500.0f, "behaviour");
    el.props.setFloat("directionSpread", 22.0f, 0.0f, 180.0f, "behaviour");
    el.props.setFloat("airResistance", 0.06f, 0.0f, 10.0f, "behaviour");
    el.props.setFloat("lifetime", 8.5f, 0.05f, 20.0f, "behaviour");
    el.props.setFloat("lifetimeRandom", 0.75f, 0.0f, 0.95f, "behaviour");
    el.props.setFloat("particleScale", 2.5f, 0.25f, 16.0f, "appearance");
    el.props.setFloat("sizeRandom", 1.0f, 0.0f, 1.0f, "appearance");
    el.props.setFloat("opacityRandom", 0.35f, 0.0f, 1.0f, "appearance");
    el.props.setString("sizeOverLife", "HoldFadeOut",
                       "sel Linear FadeInOut EaseOut EaseIn Pulse Constant HoldFadeOut", "appearance");
    el.props.setString("opacityOverLife", "Constant",
                       "sel FadeInOut Linear EaseOut EaseIn Pulse Constant HoldFadeOut", "appearance");
    el.props.setFloat("fadeInAndOutTime", 0.375f, 0.0f, 0.5f, "appearance");
    el.props.setFloat("startSize", 1.0f, 0.0f, 20.0f, "appearance");
    el.props.setFloat("fadeInSize", 1.0f, 0.0f, 20.0f, "appearance");
    el.props.setFloat("endSize", 0.0f, 0.0f, 20.0f, "appearance");
    el.props.setColorArgb("color", {255, 255, 255, 255}, "crgba", "1_overall");
    el.props.setColorHsla("ColorFrom", {0.0f, 0.0f, 1.0f, 1.0f}, "appearance");
    el.props.setColorHsla("ColorTo", {0.0f, 0.0f, 1.0f, 1.0f}, "appearance");
    el.props.setBool("useMidColor", false, "appearance");
    el.props.setFloat("colorRandomHue", 0.0f, 0.0f, 1.0f, "appearance");
    el.props.setFloat("orbitalSpinAmp", 20.0f, 0.0f, 200.0f, "behaviour");
    el.props.setFloat("orbitalSpinFreq", 0.5f, 0.0f, 10.0f, "behaviour");
    el.props.setFloat("orbitalSpinFadeIn", 1.0f, 0.0f, 5.0f, "behaviour");
    el.props.setFloat("sideSineWaveFreq", 0.0f, 0.0f, 10.0f, "waveBehaviour");
    el.props.setFloat("sideSineWaveFreqRandom", 0.0f, -10.0f, 10.0f, "waveBehaviour");
    el.props.setFloat("sideSineWaveMag", 0.0f, 0.0f, 10.0f, "waveBehaviour");
    el.props.setFloat("sideSineWaveMagRandom", 0.0f, -10.0f, 10.0f, "waveBehaviour");
    el.props.setVec2("gravity", {0.0f, 0.0f}, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("gravityZ", 0.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("windX", 0.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("windY", 0.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("windZ", -140.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("turbulenceAffectPos", 0.0f, 0.0f, 500.0f, "4_turbulence");
    el.props.setFloat("turbulenceAffectSize", 0.45f, 0.0f, 2.0f, "4_turbulence");
    el.props.setFloat("turbulenceAffectOpacity", 0.0f, 0.0f, 1.0f, "4_turbulence");
    el.props.setFloat("turbulenceScale", 2.0f, 0.1f, 10.0f, "4_turbulence");
    el.props.setFloat("turbulenceEvolution", 1.5f, 0.0f, 5.0f, "4_turbulence");
    el.props.setInt("turbulenceOctaves", 3, 1, 3, "4_turbulence");
    el.props.setFloat("turbulenceFadeIn", 0.5f, 0.0f, 5.0f, "4_turbulence");
    el.props.setString("auxEmitMode", "Off", "sel Off Continuously AtBounce AtDeath", "5_auxSystem");
    el.props.setBool("camera3DEnabled", true, "6_cameraDof");
    el.props.setFloat("perspectiveFov", 64.0f, 15.0f, 170.0f, "1_overall");
    el.props.setFloat("cameraDistance", 680.0f, 80.0f, 5000.0f, "6_cameraDof");
    el.props.setFloat("cameraOrbitYaw", 0.0f, -180.0f, 180.0f, "6_cameraDof");
    el.props.setFloat("cameraOrbitPitch", 0.0f, -85.0f, 85.0f, "6_cameraDof");
    el.props.setFloat("nearCameraFadeOutDistance", 35.0f, 0.0f, 500.0f, "appearance");
    el.props.setBool("dofEnabled", false, "6_cameraDof");
    el.props.setBool("velocityAngle", false, "appearance");
    el.props.setFloat("trailLength", 0.0f, 0.0f, 5.0f, "appearance");
    el.props.setFloat("hdrIntensity", 1.0f, 0.0f, 16.0f, "appearance");
    return true;
  }
  if (matchesPreset(kParticlePresets[1], presetIdOrLabel)) {
    upgradeParticlesParticular3D(el);
    el.props.setString("particleShape", "BokehRing",
                       "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
    el.props.getOrAdd("SpawnArea").value = std::string("Box3D");
    el.props.setInt("CountLimit", 800, 1, 50000, "1_overall");
    el.props.setFloat("particlesPerSec", 90.0f, 0.0f, 5000.0f, "1_overall");
    el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
    el.props.setFloat("emitterSizeZ", 350.0f, 0.0f, 1000.0f, "1_overall");
    el.props.setFloat("preRunSec", 1.5f, 0.0f, 10.0f, "1_overall");
    el.props.setFloat("Speed", 45.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("airResistance", 0.6f, 0.0f, 10.0f, "behaviour");
    el.props.setFloat("particleScale", 6.0f, 0.25f, 16.0f, "appearance");
    el.props.setFloat("colorRandomHue", 0.15f, 0.0f, 1.0f, "appearance");
    el.props.setFloat("turbulenceAffectPos", 40.0f, 0.0f, 500.0f, "4_turbulence");
    el.props.setString("auxEmitMode", "Off", "sel Off Continuously AtBounce AtDeath", "5_auxSystem");
    el.props.setBool("camera3DEnabled", true, "6_cameraDof");
    el.props.setFloat("cameraDistance", 420.0f, 80.0f, 2000.0f, "6_cameraDof");
    el.props.setBool("dofEnabled", true, "6_cameraDof");
    el.props.setFloat("dofFocusDist", 420.0f, 40.0f, 2000.0f, "6_cameraDof");
    el.props.setFloat("dofAperture", 0.75f, 0.0f, 2.0f, "6_cameraDof");
    el.props.setFloat("hdrIntensity", 2.4f, 0.0f, 16.0f, "appearance");
    return true;
  }
  if (matchesPreset(kParticlePresets[2], presetIdOrLabel)) {
    upgradeParticlesParticular3D(el);
    el.props.setString("particleShape", "Streaklet",
                       "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
    el.props.getOrAdd("SpawnArea").value = std::string("Ring");
    el.props.setInt("CountLimit", 1500, 1, 50000, "1_overall");
    el.props.setFloat("particlesPerSec", 180.0f, 0.0f, 5000.0f, "1_overall");
    el.props.setMVar("measureEmitRate",
                     iota::model::MVariableFloat{{{"Constant", 0.25f, 0.0f}, {"Beat", 3.0f, 0.0f}}},
                     "mvarf 0.0 5.0",
                     "1_overall");
    el.props.setFloat("trailLength", 1.6f, 0.0f, 5.0f, "appearance");
    el.props.setFloat("Speed", 240.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("speedRandom", 120.0f, 0.0f, 500.0f, "behaviour");
    el.props.setFloat("airResistance", 1.8f, 0.0f, 10.0f, "behaviour");
    el.props.setVec2("gravity", {0.0f, 120.0f}, -500.0f, 500.0f, "behaviour");
    el.props.setBool("bounceEnabled", true, "behaviour");
    el.props.setFloat("bounceFloorY", 0.88f, 0.0f, 1.2f, "behaviour");
    el.props.setFloat("turbulenceAffectPos", 75.0f, 0.0f, 500.0f, "4_turbulence");
    el.props.setFloat("particleScale", 3.2f, 0.25f, 16.0f, "appearance");
    el.props.setColorHsla("ColorFrom", {0.08f, 1.0f, 0.72f, 1.0f}, "appearance");
    el.props.setColorHsla("ColorTo", {0.98f, 0.95f, 0.55f, 0.0f}, "appearance");
    el.props.setBool("useMidColor", false, "appearance");
    el.props.setFloat("hdrIntensity", 2.8f, 0.0f, 16.0f, "appearance");
    return true;
  }
  if (matchesPreset(kParticlePresets[3], presetIdOrLabel)) {
    upgradeParticlesParticular3D(el);
    el.props.setString("particleShape", "Sphere",
                       "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
    el.props.setFloat("feather", 0.92f, 0.0f, 1.0f, "appearance");
    el.props.getOrAdd("SpawnArea").value = std::string("Sphere");
    el.props.setInt("CountLimit", 1200, 1, 50000, "1_overall");
    el.props.setFloat("particlesPerSec", 120.0f, 0.0f, 5000.0f, "1_overall");
    el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
    el.props.setFloat("emitterSizeZ", 180.0f, 0.0f, 1000.0f, "1_overall");
    el.props.setFloat("preRunSec", 1.5f, 0.0f, 10.0f, "1_overall");
    el.props.setFloat("lifetime", 3.5f, 0.05f, 20.0f, "behaviour");
    el.props.setFloat("Speed", 35.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("airResistance", 1.1f, 0.0f, 10.0f, "behaviour");
    el.props.setFloat("turbulenceAffectPos", 120.0f, 0.0f, 500.0f, "4_turbulence");
    el.props.setFloat("turbulenceAffectSize", 0.35f, 0.0f, 2.0f, "4_turbulence");
    el.props.setInt("turbulenceOctaves", 3, 1, 3, "4_turbulence");
    el.props.setFloat("particleScale", 7.5f, 0.25f, 16.0f, "appearance");
    el.props.setBool("useMidColor", true, "appearance");
    el.props.setColorHsla("ColorFrom", {0.55f, 0.85f, 0.65f, 0.35f}, "appearance");
    el.props.setColorHsla("ColorMid", {0.72f, 0.85f, 0.55f, 0.28f}, "appearance");
    el.props.setColorHsla("ColorTo", {0.88f, 0.75f, 0.45f, 0.0f}, "appearance");
    return true;
  }
  if (matchesPreset(kParticlePresets[4], presetIdOrLabel)) {
    upgradeParticlesParticular3D(el);
    el.props.setString("particleShape", "GlowSphere",
                       "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
    el.props.setFloat("feather", 0.7f, 0.0f, 1.0f, "appearance");
    el.props.getOrAdd("SpawnArea").value = std::string("Point");
    el.props.setInt("CountLimit", 2500, 1, 50000, "1_overall");
    el.props.setFloat("particlesPerSec", 24.0f, 0.0f, 5000.0f, "1_overall");
    el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
    el.props.setFloat("Speed", 220.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("directionSpread", 140.0f, 0.0f, 180.0f, "behaviour");
    el.props.setVec2("gravity", {0.0f, 110.0f}, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("turbulenceAffectPos", 55.0f, 0.0f, 500.0f, "4_turbulence");
    el.props.setFloat("trailLength", 0.0f, 0.0f, 5.0f, "appearance");
    el.props.setString("auxEmitMode", "Continuously", "sel Off Continuously AtBounce AtDeath", "5_auxSystem");
    el.props.setFloat("auxParticlesPerSec", 28.0f, 0.0f, 60.0f, "5_auxSystem");
    el.props.setFloat("auxLifetime", 0.75f, 0.05f, 5.0f, "5_auxSystem");
    el.props.setFloat("auxSizeScale", 0.55f, 0.1f, 3.0f, "5_auxSystem");
    el.props.setFloat("hdrIntensity", 2.2f, 0.0f, 16.0f, "appearance");
    return true;
  }
  if (matchesPreset(kParticlePresets[5], presetIdOrLabel)) {
    upgradeParticlesParticular3D(el);
    el.props.setString("particleShape", "GlowSphere",
                       "sel Sprite Sphere GlowSphere Star BokehRing Streaklet", "appearance");
    el.props.getOrAdd("SpawnArea").value = std::string("LayerMask");
    el.props.setString("emitterLayer", "", "img composition:0", "1_overall");
    el.props.setInt("CountLimit", 2000, 1, 50000, "1_overall");
    el.props.setFloat("particlesPerSec", 320.0f, 0.0f, 5000.0f, "1_overall");
    el.props.setMVar("measureEmitRate", iota::model::MVariableFloat::constant(1.0f), "mvarf 0.0 5.0", "1_overall");
    el.props.setFloat("Speed", 55.0f, -500.0f, 500.0f, "behaviour");
    el.props.setFloat("turbulenceAffectPos", 65.0f, 0.0f, 500.0f, "4_turbulence");
    el.props.setFloat("airResistance", 1.4f, 0.0f, 10.0f, "behaviour");
    el.props.setFloat("lifetime", 1.3f, 0.05f, 20.0f, "behaviour");
    el.props.setFloat("particleScale", 2.8f, 0.25f, 16.0f, "appearance");
    el.props.setFloat("hdrIntensity", 2.0f, 0.0f, 16.0f, "appearance");
    return true;
  }
  return false;
}

bool applyTextPreset(iota::model::Element& el, std::string_view presetIdOrLabel) {
  if (matchesPreset(kTextPresets[0], presetIdOrLabel)) {
    upgradeTextTypography(el);
    el.props.setString("fontWeight", "Regular", "sel Default Light Regular SemiBold Bold Black", "2_typography");
    el.props.setBool("fontItalic", false, "2_typography", "b");
    el.props.setFloat("letterSpacing", 1.5f, -10.0f, 40.0f, "2_typography");
    el.props.setFloat("outlineWidth", 0.0f, 0.0f, 12.0f, "2_typography");
    el.props.setVec2("shadowOffset", {0.0f, 3.0f}, -40.0f, 40.0f, "2_typography");
    el.props.setColorArgb("shadowColor", {0, 0, 0, 140}, "crgba", "2_typography");
    el.props.setFloat("hdrIntensity", 1.0f, 0.0f, 16.0f, "appearance");
    return true;
  }
  if (matchesPreset(kTextPresets[1], presetIdOrLabel)) {
    upgradeTextTypography(el);
    el.props.setString("fontWeight", "Bold", "sel Default Light Regular SemiBold Bold Black", "2_typography");
    el.props.setFloat("letterSpacing", 2.0f, -10.0f, 40.0f, "2_typography");
    el.props.setFloat("outlineWidth", 1.5f, 0.0f, 12.0f, "2_typography");
    el.props.setColorArgb("outlineColor", {0, 220, 255, 220}, "crgba", "2_typography");
    el.props.setVec2("shadowOffset", {0.0f, 0.0f}, -40.0f, 40.0f, "2_typography");
    el.props.setColorArgb("color", {220, 250, 255, 255}, "crgba", "appearance");
    el.props.setFloat("hdrIntensity", 2.6f, 0.0f, 16.0f, "appearance");
    return true;
  }
  if (matchesPreset(kTextPresets[2], presetIdOrLabel)) {
    upgradeTextTypography(el);
    el.props.setString("fontWeight", "Black", "sel Default Light Regular SemiBold Bold Black", "2_typography");
    el.props.setFloat("letterSpacing", 0.5f, -10.0f, 40.0f, "2_typography");
    el.props.setFloat("outlineWidth", 4.0f, 0.0f, 12.0f, "2_typography");
    el.props.setColorArgb("outlineColor", {10, 10, 15, 255}, "crgba", "2_typography");
    el.props.setVec2("shadowOffset", {3.0f, 4.0f}, -40.0f, 40.0f, "2_typography");
    el.props.setColorArgb("shadowColor", {0, 0, 0, 210}, "crgba", "2_typography");
    el.props.setFloat("hdrIntensity", 1.1f, 0.0f, 16.0f, "appearance");
    return true;
  }
  if (matchesPreset(kTextPresets[3], presetIdOrLabel)) {
    upgradeTextTypography(el);
    el.props.setString("fontWeight", "Light", "sel Default Light Regular SemiBold Bold Black", "2_typography");
    el.props.setFloat("letterSpacing", 8.0f, -10.0f, 40.0f, "2_typography");
    el.props.setFloat("lineSpacing", 1.25f, 0.6f, 2.5f, "2_typography");
    el.props.setFloat("outlineWidth", 0.0f, 0.0f, 12.0f, "2_typography");
    el.props.setVec2("shadowOffset", {0.0f, 2.0f}, -40.0f, 40.0f, "2_typography");
    el.props.setColorArgb("shadowColor", {0, 0, 0, 160}, "crgba", "2_typography");
    el.props.setFloat("hdrIntensity", 1.2f, 0.0f, 16.0f, "appearance");
    return true;
  }
  return false;
}

bool applyShakePreset(iota::model::Element& el, std::string_view presetIdOrLabel) {
  if (matchesPreset(kShakePresets[0], presetIdOrLabel)) {
    resetShakeToNeutral(el);
    el.props.setString("style", "Normal", "sel Normal Twitchy Jumpy", "2_shakeMaster");
    el.props.setFloat("amplitude", 0.24f, 0.0f, 5.0f, "2_shakeMaster");
    el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
    el.props.setFloat("frequency", 0.8f, 0.05f, 30.0f, "2_shakeMaster");
    el.props.setFloat("phase", 1.0f, -100.0f, 100.0f, "2_shakeMaster");
    el.props.setFloat("zDist", 1.0f, 0.15f, 3.0f, "2_shakeMaster");
    el.props.setInt("octaves", 3, 1, 10, "2_shakeMaster");
    el.props.setFloat("xRandAmp", 0.075f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("xRandFreq", 1.0f, 0.1f, 5.0f, "3_axes");
    el.props.setFloat("yRandAmp", 0.083f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("yRandFreq", 1.0f, 0.1f, 5.0f, "3_axes");
    el.props.setFloat("zRandAmp", 0.0f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("tiltRandAmp", 3.2f, 0.0f, 45.0f, "3_axes");
    el.props.setFloat("tiltRandFreq", 0.65f, 0.1f, 5.0f, "3_axes");
    el.props.setFloat("tiltWaveAmp", 2.2f, 0.0f, 45.0f, "3_axes");
    el.props.setFloat("tiltWaveFreq", 0.38f, 0.1f, 5.0f, "3_axes");
    el.props.setFloat("tiltPhase", 2.6f, -20.0f, 20.0f, "3_axes");
    el.props.setBool("motionBlur", false, "5_motionAndCrop", "b");
    el.props.setFloat("moBlurLength", 1.0f, 0.0f, 4.0f, "5_motionAndCrop");
    return true;
  }
  if (matchesPreset(kShakePresets[1], presetIdOrLabel)) {
    resetShakeToNeutral(el);
    el.props.setFloat("amplitude", 0.25f, 0.0f, 5.0f, "2_shakeMaster");
    el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
    el.props.setFloat("frequency", 1.8f, 0.05f, 30.0f, "2_shakeMaster");
    el.props.setInt("octaves", 2, 1, 10, "2_shakeMaster");
    el.props.setFloat("xRandAmp", 0.12f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("yRandAmp", 0.10f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zRandAmp", 0.04f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("tiltRandAmp", 2.0f, 0.0f, 45.0f, "3_axes");
    el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
    el.props.setFloat("moBlurLength", 0.50f, 0.0f, 4.0f, "5_motionAndCrop");
    return true;
  }
  if (matchesPreset(kShakePresets[2], presetIdOrLabel)) {
    resetShakeToNeutral(el);
    el.props.setFloat("amplitude", 0.05f, 0.0f, 5.0f, "2_shakeMaster");
    el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"SoundKeys1", 1.6f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
    el.props.setFloat("frequency", 9.0f, 0.05f, 30.0f, "2_shakeMaster");
    el.props.setInt("octaves", 4, 1, 10, "2_shakeMaster");
    el.props.setFloat("xRandAmp", 0.20f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("yRandAmp", 0.18f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zRandAmp", 0.12f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("tiltRandAmp", 5.0f, 0.0f, 45.0f, "3_axes");
    el.props.setFloat("twitchAmp", 0.35f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("redAmp", 1.12f, 0.0f, 3.0f, "4_channels");
    el.props.setFloat("blueAmp", 0.88f, 0.0f, 3.0f, "4_channels");
    el.props.setFloat("redPhase", 0.015f, -10.0f, 10.0f, "4_channels");
    el.props.setFloat("bluePhase", -0.015f, -10.0f, 10.0f, "4_channels");
    el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
    el.props.setFloat("moBlurLength", 1.2f, 0.0f, 4.0f, "5_motionAndCrop");
    return true;
  }
  if (matchesPreset(kShakePresets[3], presetIdOrLabel)) {
    resetShakeToNeutral(el);
    el.props.setString("style", "Twitchy", "sel Normal Twitchy Jumpy", "2_shakeMaster");
    el.props.setFloat("stillness", 0.70f, 0.0f, 1.0f, "2_shakeMaster");
    el.props.setFloat("twitchFreq", 2.0f, 0.05f, 20.0f, "2_shakeMaster");
    el.props.setFloat("amplitude", 0.55f, 0.0f, 5.0f, "2_shakeMaster");
    el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
    el.props.setFloat("frequency", 12.0f, 0.05f, 30.0f, "2_shakeMaster");
    el.props.setInt("octaves", 4, 1, 10, "2_shakeMaster");
    el.props.setFloat("xRandAmp", 0.22f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("yRandAmp", 0.18f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zRandAmp", 0.10f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("tiltRandAmp", 5.5f, 0.0f, 45.0f, "3_axes");
    el.props.setFloat("twitchAmp", 0.45f, 0.0f, 1.0f, "3_axes");
    el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
    el.props.setFloat("moBlurLength", 1.1f, 0.0f, 4.0f, "5_motionAndCrop");
    el.props.setInt("blurSamples", 20, 4, 48, "5_motionAndCrop");
    return true;
  }
  if (matchesPreset(kShakePresets[4], presetIdOrLabel)) {
    resetShakeToNeutral(el);
    el.props.setString("style", "Jumpy", "sel Normal Twitchy Jumpy", "2_shakeMaster");
    el.props.setFloat("drift", 0.25f, 0.0f, 1.0f, "2_shakeMaster");
    el.props.setFloat("centerBias", 1.5f, 0.0f, 10.0f, "2_shakeMaster");
    el.props.setFloat("amplitude", 0.50f, 0.0f, 5.0f, "2_shakeMaster");
    el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
    el.props.setFloat("frequency", 5.0f, 0.05f, 30.0f, "2_shakeMaster");
    el.props.setInt("octaves", 2, 1, 10, "2_shakeMaster");
    el.props.setFloat("xRandAmp", 0.20f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("yRandAmp", 0.15f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zRandAmp", 0.12f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("tiltRandAmp", 4.0f, 0.0f, 45.0f, "3_axes");
    el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
    el.props.setFloat("moBlurLength", 0.85f, 0.0f, 4.0f, "5_motionAndCrop");
    return true;
  }
  if (matchesPreset(kShakePresets[5], presetIdOrLabel)) {
    resetShakeToNeutral(el);
    el.props.setFloat("amplitude", 0.85f, 0.0f, 5.0f, "2_shakeMaster");
    el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
    el.props.setFloat("frequency", 4.0f, 0.05f, 30.0f, "2_shakeMaster");
    el.props.setInt("octaves", 2, 1, 10, "2_shakeMaster");
    el.props.setFloat("xRandAmp", 0.06f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("yRandAmp", 0.06f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zRandAmp", 0.15f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zWaveAmp", 0.28f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zWaveFreq", 1.0f, 0.1f, 5.0f, "3_axes");
    el.props.setFloat("tiltRandAmp", 0.0f, 0.0f, 45.0f, "3_axes");
    el.props.setFloat("tiltWaveAmp", 2.5f, 0.0f, 45.0f, "3_axes");
    el.props.setFloat("tiltWaveFreq", 0.5f, 0.1f, 5.0f, "3_axes");
    el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
    el.props.setFloat("moBlurLength", 1.0f, 0.0f, 4.0f, "5_motionAndCrop");
    return true;
  }
  if (matchesPreset(kShakePresets[6], presetIdOrLabel)) {
    resetShakeToNeutral(el);
    el.props.setString("style", "Twitchy", "sel Normal Twitchy Jumpy", "2_shakeMaster");
    el.props.setFloat("stillness", 0.55f, 0.0f, 1.0f, "2_shakeMaster");
    el.props.setFloat("twitchFreq", 3.0f, 0.05f, 20.0f, "2_shakeMaster");
    el.props.setFloat("amplitude", 0.55f, 0.0f, 5.0f, "2_shakeMaster");
    el.props.setMVar("measureAmplitude", iota::model::MVariableFloat{{{"Beat", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_shakeMaster");
    el.props.setFloat("frequency", 16.0f, 0.05f, 30.0f, "2_shakeMaster");
    el.props.setInt("octaves", 5, 1, 10, "2_shakeMaster");
    el.props.setFloat("xRandAmp", 0.22f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("yRandAmp", 0.16f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("zRandAmp", 0.10f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("tiltRandAmp", 4.5f, 0.0f, 45.0f, "3_axes");
    el.props.setFloat("twitchAmp", 0.85f, 0.0f, 1.0f, "3_axes");
    el.props.setFloat("redAmp", 1.35f, 0.0f, 3.0f, "4_channels");
    el.props.setFloat("greenAmp", 1.0f, 0.0f, 3.0f, "4_channels");
    el.props.setFloat("blueAmp", 0.70f, 0.0f, 3.0f, "4_channels");
    el.props.setFloat("redPhase", 0.05f, -10.0f, 10.0f, "4_channels");
    el.props.setFloat("bluePhase", -0.05f, -10.0f, 10.0f, "4_channels");
    el.props.setFloat("rgbRandomness", 0.55f, 0.0f, 2.0f, "4_channels");
    el.props.setFloat("rgbFrequency", 8.0f, 0.05f, 30.0f, "4_channels");
    el.props.setBool("motionBlur", true, "5_motionAndCrop", "b");
    el.props.setFloat("moBlurLength", 0.80f, 0.0f, 4.0f, "5_motionAndCrop");
    return true;
  }
  return false;
}

bool applyTwitchPreset(iota::model::Element& el, std::string_view presetIdOrLabel) {
  if (matchesPreset(kTwitchPresets[0], presetIdOrLabel)) {
    resetTwitchToNeutral(el);
    el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
    el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
    el.props.setString("twitchMode", "Direct", "sel Direct Random Pulse Stutter Smooth", "2_twitchMaster");
    el.props.setBool("motionBlur", true, "2_twitchMaster", "b");
    el.props.setFloat("moBlurLength", 1.0f, 0.0f, 4.0f, "2_twitchMaster");
    el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
    el.props.setBool("enableScale", true, "3_twitchEnable", "b");
    el.props.setBool("enableLight", false, "3_twitchEnable", "b");
    el.props.setBool("enableColor", false, "3_twitchEnable", "b");
    el.props.setBool("enableBlur", false, "3_twitchEnable", "b");
    el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
    el.props.setString("slideDirection", "Up", "sel Both Horizontal Vertical Diagonal Up Down Left Right CustomAngle", "4_twitchSlideScale");
    el.props.setFloat("slideAmount", 0.25f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setFloat("slideRandomness", 0.0f, 0.0f, 1.0f, "4_twitchSlideScale");
    el.props.setFloat("slideRgbSplit", 0.25f, 0.0f, 2.0f, "4_twitchSlideScale");
    el.props.setFloat("scaleAmount", 0.12f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setString("scaleDirection", "ZoomIn", "sel ZoomIn ZoomOut Both", "4_twitchSlideScale");
    el.props.setFloat("scaleRotation", 0.0f, 0.0f, 45.0f, "4_twitchSlideScale");
    el.props.setFloat("scaleRandomness", 0.0f, 0.0f, 1.0f, "4_twitchSlideScale");
    return true;
  }
  if (matchesPreset(kTwitchPresets[1], presetIdOrLabel)) {
    resetTwitchToNeutral(el);
    el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
    el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"Nothing", 0.0f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
    el.props.setString("twitchMode", "Random", "sel Direct Random Pulse Stutter Smooth", "2_twitchMaster");
    el.props.setFloat("threshold", 0.30f, 0.0f, 0.95f, "2_twitchMaster");
    el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
    el.props.setBool("enableScale", true, "3_twitchEnable", "b");
    el.props.setBool("enableLight", true, "3_twitchEnable", "b");
    el.props.setBool("enableColor", false, "3_twitchEnable", "b");
    el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
    el.props.setBool("enableSlice", true, "3_twitchEnable", "b");
    el.props.setMVar("measureSlide", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "4_twitchSlideScale");
    el.props.setString("slideDirection", "Up", "sel Both Horizontal Vertical Diagonal Up Down Left Right CustomAngle", "4_twitchSlideScale");
    el.props.setFloat("slideAmount", 0.22f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setFloat("slideRandomness", 0.15f, 0.0f, 1.0f, "4_twitchSlideScale");
    el.props.setFloat("slideRgbSplit", 0.35f, 0.0f, 2.0f, "4_twitchSlideScale");
    el.props.setMVar("measureScale", iota::model::MVariableFloat{{{"SoundKeys1", 1.0f, 0.0f}}}, "mvarf 0.0 5.0", "4_twitchSlideScale");
    el.props.setFloat("scaleAmount", 0.16f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setString("scaleDirection", "ZoomIn", "sel ZoomIn ZoomOut Both", "4_twitchSlideScale");
    el.props.setFloat("scaleRotation", 0.0f, 0.0f, 45.0f, "4_twitchSlideScale");
    el.props.setFloat("scaleRandomness", 0.10f, 0.0f, 1.0f, "4_twitchSlideScale");
    el.props.setMVar("measureLight", iota::model::MVariableFloat{{{"SoundKeys2", 1.20f, 0.0f}}}, "mvarf 0.0 5.0", "5_twitchLightColor");
    el.props.setFloat("lightAmount", 0.75f, 0.0f, 3.0f, "5_twitchLightColor");
    el.props.setString("lightBehavior", "Brighten", "sel Brighten Darken Both", "5_twitchLightColor");
    el.props.setFloat("lightRandomness", 0.25f, 0.0f, 1.0f, "5_twitchLightColor");
    el.props.setMVar("measureSlice", iota::model::MVariableFloat{{{"SoundKeys3", 1.30f, 0.0f}}}, "mvarf 0.0 5.0", "6_twitchBlurSlice");
    el.props.setFloat("sliceAmount", 0.30f, 0.0f, 1.0f, "6_twitchBlurSlice");
    el.props.setInt("sliceCount", 22, 2, 96, "6_twitchBlurSlice");
    el.props.setFloat("sliceRandomness", 0.50f, 0.0f, 1.0f, "6_twitchBlurSlice");
    return true;
  }
  if (matchesPreset(kTwitchPresets[2], presetIdOrLabel)) {
    resetTwitchToNeutral(el);
    el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
    el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 1.55f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
    el.props.setFloat("speed", 14.0f, 0.1f, 60.0f, "2_twitchMaster");
    el.props.setString("twitchMode", "Random", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
    el.props.setFloat("threshold", 0.40f, 0.0f, 0.95f, "2_twitchMaster");
    el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
    el.props.setBool("enableScale", true, "3_twitchEnable", "b");
    el.props.setBool("enableLight", true, "3_twitchEnable", "b");
    el.props.setBool("enableColor", false, "3_twitchEnable", "b");
    el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
    el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
    el.props.setFloat("slideAmount", 0.25f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setFloat("slideRgbSplit", 0.45f, 0.0f, 2.0f, "4_twitchSlideScale");
    el.props.setFloat("scaleAmount", 0.22f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setFloat("lightAmount", 0.65f, 0.0f, 3.0f, "5_twitchLightColor");
    return true;
  }
  if (matchesPreset(kTwitchPresets[3], presetIdOrLabel)) {
    resetTwitchToNeutral(el);
    el.props.setFloat("amount", 0.0f, 0.0f, 5.0f, "2_twitchMaster");
    el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"Beat", 1.85f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
    el.props.setFloat("speed", 18.0f, 0.1f, 60.0f, "2_twitchMaster");
    el.props.setString("twitchMode", "Pulse", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
    el.props.setFloat("threshold", 0.25f, 0.0f, 0.95f, "2_twitchMaster");
    el.props.setBool("enableSlide", false, "3_twitchEnable", "b");
    el.props.setBool("enableScale", true, "3_twitchEnable", "b");
    el.props.setBool("enableLight", true, "3_twitchEnable", "b");
    el.props.setBool("enableColor", false, "3_twitchEnable", "b");
    el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
    el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
    el.props.setFloat("scaleAmount", 0.28f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setString("scaleDirection", "ZoomIn", "sel ZoomIn ZoomOut Both", "4_twitchSlideScale");
    el.props.setFloat("scaleRotation", 2.0f, 0.0f, 45.0f, "4_twitchSlideScale");
    el.props.setFloat("lightAmount", 1.20f, 0.0f, 3.0f, "5_twitchLightColor");
    el.props.setString("lightBehavior", "Both", "sel Brighten Darken Both", "5_twitchLightColor");
    el.props.setString("blurDirection", "RadialZoom", "sel Directional RadialZoom Isotropic", "6_twitchBlurSlice");
    el.props.setFloat("blurAmount", 0.50f, 0.0f, 1.5f, "6_twitchBlurSlice");
    return true;
  }
  if (matchesPreset(kTwitchPresets[4], presetIdOrLabel)) {
    resetTwitchToNeutral(el);
    el.props.setFloat("amount", 0.25f, 0.0f, 5.0f, "2_twitchMaster");
    el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 1.40f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
    el.props.setFloat("speed", 16.0f, 0.1f, 60.0f, "2_twitchMaster");
    el.props.setString("twitchMode", "Stutter", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
    el.props.setFloat("threshold", 0.45f, 0.0f, 0.95f, "2_twitchMaster");
    el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
    el.props.setBool("enableScale", false, "3_twitchEnable", "b");
    el.props.setBool("enableLight", true, "3_twitchEnable", "b");
    el.props.setBool("enableColor", true, "3_twitchEnable", "b");
    el.props.setBool("enableBlur", false, "3_twitchEnable", "b");
    el.props.setBool("enableSlice", true, "3_twitchEnable", "b");
    el.props.setFloat("slideAmount", 0.18f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setString("slideDirection", "Horizontal", "sel Both Horizontal Vertical Diagonal", "4_twitchSlideScale");
    el.props.setFloat("slideRgbSplit", 0.65f, 0.0f, 2.0f, "4_twitchSlideScale");
    el.props.setFloat("colorAmount", 0.65f, 0.0f, 1.0f, "5_twitchLightColor");
    el.props.setString("colorMode", "ChannelSwap", "sel HueShift Tint Invert ChannelSwap", "5_twitchLightColor");
    el.props.setFloat("sliceAmount", 0.42f, 0.0f, 1.0f, "6_twitchBlurSlice");
    el.props.setInt("sliceCount", 24, 2, 96, "6_twitchBlurSlice");
    el.props.setFloat("sliceRgbSplit", 0.75f, 0.0f, 2.0f, "6_twitchBlurSlice");
    return true;
  }
  if (matchesPreset(kTwitchPresets[5], presetIdOrLabel)) {
    resetTwitchToNeutral(el);
    el.props.setFloat("amount", 0.35f, 0.0f, 5.0f, "2_twitchMaster");
    el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 0.85f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
    el.props.setFloat("speed", 9.0f, 0.1f, 60.0f, "2_twitchMaster");
    el.props.setString("twitchMode", "Random", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
    el.props.setFloat("threshold", 0.52f, 0.0f, 0.95f, "2_twitchMaster");
    el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
    el.props.setBool("enableScale", false, "3_twitchEnable", "b");
    el.props.setBool("enableLight", false, "3_twitchEnable", "b");
    el.props.setBool("enableColor", true, "3_twitchEnable", "b");
    el.props.setBool("enableBlur", true, "3_twitchEnable", "b");
    el.props.setBool("enableSlice", true, "3_twitchEnable", "b");
    el.props.setString("slideDirection", "Horizontal", "sel Both Horizontal Vertical Diagonal", "4_twitchSlideScale");
    el.props.setFloat("slideAmount", 0.24f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setFloat("slideRgbSplit", 0.55f, 0.0f, 2.0f, "4_twitchSlideScale");
    el.props.setString("colorMode", "HueShift", "sel HueShift Tint Invert ChannelSwap", "5_twitchLightColor");
    el.props.setFloat("colorAmount", 0.35f, 0.0f, 1.0f, "5_twitchLightColor");
    el.props.setFloat("blurAmount", 0.28f, 0.0f, 1.5f, "6_twitchBlurSlice");
    el.props.setFloat("sliceAmount", 0.28f, 0.0f, 1.0f, "6_twitchBlurSlice");
    el.props.setInt("sliceCount", 36, 2, 96, "6_twitchBlurSlice");
    return true;
  }
  if (matchesPreset(kTwitchPresets[6], presetIdOrLabel)) {
    resetTwitchToNeutral(el);
    el.props.setFloat("amount", 0.20f, 0.0f, 5.0f, "2_twitchMaster");
    el.props.setMVar("measureAmount", iota::model::MVariableFloat{{{"SoundKeys1", 0.55f, 0.0f}}}, "mvarf 0.0 5.0", "2_twitchMaster");
    el.props.setFloat("speed", 6.0f, 0.1f, 60.0f, "2_twitchMaster");
    el.props.setString("twitchMode", "Smooth", "sel Random Pulse Stutter Smooth", "2_twitchMaster");
    el.props.setFloat("threshold", 0.35f, 0.0f, 0.95f, "2_twitchMaster");
    el.props.setBool("enableSlide", true, "3_twitchEnable", "b");
    el.props.setBool("enableScale", true, "3_twitchEnable", "b");
    el.props.setBool("enableLight", true, "3_twitchEnable", "b");
    el.props.setBool("enableColor", false, "3_twitchEnable", "b");
    el.props.setBool("enableBlur", false, "3_twitchEnable", "b");
    el.props.setBool("enableSlice", false, "3_twitchEnable", "b");
    el.props.setFloat("slideAmount", 0.10f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setFloat("slideRgbSplit", 0.15f, 0.0f, 2.0f, "4_twitchSlideScale");
    el.props.setFloat("scaleAmount", 0.12f, 0.0f, 1.5f, "4_twitchSlideScale");
    el.props.setFloat("scaleRotation", 1.5f, 0.0f, 45.0f, "4_twitchSlideScale");
    el.props.setFloat("lightAmount", 0.25f, 0.0f, 3.0f, "5_twitchLightColor");
    return true;
  }
  return false;
}

}  // namespace

bool propertyEntryMatchesFilter(iota::model::ElementType ownerType,
                                std::string_view key,
                                const iota::model::PropertyEntry& entry,
                                std::string_view filter) {
  if (filter.empty()) return true;
  if (containsIgnoreCase(key, filter)) return true;
  const std::string disp = iota::model::formatPropertyDisplayName(ownerType, key);
  if (containsIgnoreCase(disp, filter)) return true;
  if (const auto* doc = iota::model::findPropertyDoc(ownerType, key)) {
    if (containsIgnoreCase(doc->summary, filter) || containsIgnoreCase(doc->usage, filter)) {
      return true;
    }
  }
  for (const auto& ch : entry.children) {
    if (propertyEntryMatchesFilter(ownerType, ch.key, ch.entry, filter)) {
      return true;
    }
  }
  return false;
}

std::vector<PropertyGroupDesc> buildPropertySchema(iota::model::PropertyBag& bag,
                                                   iota::model::ElementType ownerType,
                                                   const PropertySchemaOptions& options) {
  std::map<std::string, std::vector<PropertyFieldDesc>> grouped;
  for (auto& bagItem : bag.items()) {
    const auto spec = iota::model::parseTypeTag(bagItem.entry.typeTag);
    if (spec.tag == iota::model::PropertyTypeTag::HiddenInt && !options.showHiddenProperties) {
      continue;
    }
    if (!propertyEntryMatchesFilter(ownerType, bagItem.key, bagItem.entry, options.filter)) {
      continue;
    }
    const std::string tag = bagItem.entry.groupTag.empty() ? "misc" : bagItem.entry.groupTag;
    PropertyFieldDesc field;
    field.key = bagItem.key;
    field.entry = &bagItem.entry;
    field.typeSpec = spec;
    field.displayName = iota::model::formatPropertyDisplayName(ownerType, bagItem.key);
    grouped[tag].push_back(std::move(field));
  }

  std::vector<PropertyGroupDesc> out;
  out.reserve(grouped.size());
  for (auto& [tag, fields] : grouped) {
    std::stable_sort(fields.begin(), fields.end(), [](const PropertyFieldDesc& a, const PropertyFieldDesc& b) {
      return a.entry->order < b.entry->order;
    });
    PropertyGroupDesc grp;
    grp.tag = tag;
    grp.displayName = iota::model::formatGroupDisplayName(tag);
    if (const auto* gdoc = iota::model::findGroupDoc(tag)) {
      grp.summary = std::string(gdoc->summary);
    }
    grp.fields = std::move(fields);
    out.push_back(std::move(grp));
  }
  return out;
}

iota::model::Element* addInlineEffect(iota::model::Project& project,
                                      std::vector<iota::model::Element>& fxList,
                                      iota::model::ElementType fxType) {
  auto fx = iota::model::createDefaultElement(fxType);
  iota::model::assignFreshElementId(project, fx);
  if (fxType == iota::model::ElementType::BlurEffect) {
    fx.props.setInt("sourceCompositionIndex", 0, 0, 16, "1_appearance");
  } else {
    fx.props.setString("TargetImage", "composition:0", "img composition:0", "1_appearance");
    if (fx.props.contains("targetImage")) {
      fx.props.setString("targetImage", "composition:0", "img composition:0", "1_appearance");
    }
    if (fxType == iota::model::ElementType::MirrorEffect) {
      fx.props.setString("blendMode", "Opaque", "_child Alpha PreMulAlpha Screen Add AddAlpha Opaque", "1_appearance");
    }
  }
  fxList.push_back(std::move(fx));
  return &fxList.back();
}

bool removeInlineEffect(std::vector<iota::model::Element>& fxList, int index) {
  if (index < 0 || index >= static_cast<int>(fxList.size())) {
    return false;
  }
  fxList.erase(fxList.begin() + index);
  return true;
}

bool moveInlineEffect(std::vector<iota::model::Element>& fxList, int fromIndex, int toIndex) {
  if (fromIndex < 0 || toIndex < 0 || fromIndex == toIndex ||
      fromIndex >= static_cast<int>(fxList.size()) ||
      toIndex >= static_cast<int>(fxList.size())) {
    return false;
  }
  std::swap(fxList[static_cast<size_t>(fromIndex)], fxList[static_cast<size_t>(toIndex)]);
  return true;
}

bool setInlineEffectEnabled(std::vector<iota::model::Element>& fxList, int index, bool enabled) {
  if (index < 0 || index >= static_cast<int>(fxList.size())) {
    return false;
  }
  fxList[static_cast<size_t>(index)].props.setBool("visible", enabled, "0_general", "b");
  return true;
}

bool needsAudioProviderTemporalUpgrade(const iota::model::Element& el) {
  return !el.props.contains("useAttackRelease") || !el.props.contains("temporalSmooth") ||
         !el.props.contains("attackMs") || !el.props.contains("releaseMs");
}

void upgradeAudioProviderTemporal(iota::model::Element& el) {
  if (!el.props.contains("useAttackRelease")) el.props.setBool("useAttackRelease", true, "2_temporal", "b");
  if (!el.props.contains("temporalSmooth")) el.props.setFloat("temporalSmooth", 0.5f, 0.0f, 1.0f, "2_temporal");
  if (!el.props.contains("attackMs")) el.props.setFloat("attackMs", 25.0f, 0.0f, 250.0f, "2_temporal");
  if (!el.props.contains("releaseMs")) el.props.setFloat("releaseMs", 150.0f, 0.0f, 1000.0f, "2_temporal");
}

bool needsAudioProviderFreqSmoothUpgrade(const iota::model::Element& el) {
  return !el.props.contains("freqSmoothMode");
}

void upgradeAudioProviderFreqSmooth(iota::model::Element& el) {
  el.props.setString("freqSmoothMode", "None",
                     "sel None MovingAverage Gaussian SavitzkyGolay",
                     "3_frequencySmooth");
  if (!el.props.contains("freqSmoothRadius")) el.props.setFloat("freqSmoothRadius", 2.0f, 0.0f, 8.0f, "3_frequencySmooth");
  if (!el.props.contains("freqSmoothStrength")) el.props.setFloat("freqSmoothStrength", 0.7f, 0.0f, 1.0f, "3_frequencySmooth");
}

bool needsBarsCurveHdrUpgrade(const iota::model::Element& el) {
  return !el.props.contains("curveInterpolation") || !el.props.contains("curveSubdivisions") ||
         !el.props.contains("hdrIntensity") || !el.props.contains("measureHdrIntensity");
}

void upgradeBarsCurveHdr(iota::model::Element& el) {
  if (!el.props.contains("curveInterpolation")) {
    el.props.setString("curveInterpolation", "None", "sel None Linear CatmullRom CubicBSpline", "1_bars");
  }
  if (!el.props.contains("curveSubdivisions")) {
    el.props.setInt("curveSubdivisions", 4, 1, 8, "1_bars");
  }
  if (!el.props.contains("hdrIntensity")) {
    el.props.setFloat("hdrIntensity", 1.0f, 0.0f, 16.0f, "1_bars");
  }
  if (!el.props.contains("measureHdrIntensity")) {
    el.props.setMVar("measureHdrIntensity",
                     iota::model::MVariableFloat{{{"Nothing", 1.0f, 0.0f}}},
                     "mvarf 0.0 8.0",
                     "1_bars");
  }
}

bool needsParticlesParticular3DUpgrade(const iota::model::Element& el) {
  return !el.props.contains("turbulenceAffectPos") || !el.props.contains("measurePhysicsTime");
}

void upgradeParticlesParticular3D(iota::model::Element& el) {
  const auto defEl = iota::model::createDefaultElement(iota::model::ElementType::Particles);
  for (const auto& defItem : defEl.props.items()) {
    if (!el.props.contains(defItem.key)) {
      el.props.items().push_back(defItem);
    }
  }
  el.props.getOrAdd("CountLimit").typeTag = "i 1 50000";
  el.props.getOrAdd("trailLength").typeTag = "f 0.0 5.0";
  el.props.getOrAdd("emitterSizeZ").typeTag = "f 0.0 4000.0";
  el.props.getOrAdd("perspectiveFov").typeTag = "f 15.0 170.0";
  el.props.getOrAdd("cameraDistance").typeTag = "f 80.0 5000.0";
  el.props.getOrAdd("dofFocusDist").typeTag = "f 40.0 5000.0";
  el.props.getOrAdd("sizeOverLife").typeTag =
      "sel Linear FadeInOut EaseOut EaseIn Pulse Constant HoldFadeOut";
  el.props.getOrAdd("opacityOverLife").typeTag =
      "sel FadeInOut Linear EaseOut EaseIn Pulse Constant HoldFadeOut";
  el.props.getOrAdd("SpawnArea").typeTag =
      "_child HorizontalLine Rectangle Point Box3D Sphere Ring Grid LayerMask";
  el.props.getOrAdd("ForceField").typeTag =
      "_child None Vortex Attract Repel TurbulentVortex";
}

bool needsBlurAdvancedUpgrade(const iota::model::Element& el) {
  return !el.props.contains("measureBlurRadius") || !el.props.contains("blurType");
}

void upgradeBlurAdvanced(iota::model::Element& el) {
  if (!el.props.contains("measureBlurRadius")) {
    el.props.setMVar("measureBlurRadius",
                     iota::model::MVariableFloat{{{"Nothing", 0.5f, 0.5f}}},
                     "mvarf 0.0 3.0",
                     "2_blur");
  }
  if (!el.props.contains("blurType")) {
    el.props.setString("blurType", "DualKawase",
                       "sel DualKawase Gaussian Radial Directional", "2_blur");
  }
  if (!el.props.contains("blurAngle")) {
    el.props.setFloat("blurAngle", 0.0f, 0.0f, 360.0f, "2_blur");
  }
  if (!el.props.contains("blurCenter")) {
    el.props.setVec2("blurCenter", {0.5f, 0.5f}, 0.0f, 1.0f, "2_blur");
  }
  el.props.getOrAdd("sourceCompositionIndex").typeTag = "i 0 5";
  el.props.getOrAdd("blurRadius").typeTag = "f 0.0 6.0";
}

bool needsMotionBlurAdvancedUpgrade(const iota::model::Element& el) {
  return !el.props.contains("shutterAngle");
}

void upgradeMotionBlurAdvanced(iota::model::Element& el) {
  el.props.getOrAdd("motionSource").typeTag = "_child EffectTransform Manual Temporal Hybrid";
  el.props.setFloat("shutterAngle", 180.0f, 0.0f, 720.0f, "2_motionBlur");
  el.props.setFloat("shutterPhase", 0.0f, -0.5f, 0.5f, "2_motionBlur");
  el.props.setInt("blurSamples", 24, 8, 64, "2_motionBlur");
  el.props.setVec2("blurCenter", {0.5f, 0.5f}, 0.0f, 1.0f, "2_motionBlur");
  el.props.setFloat("manualAngle", 0.0f, 0.0f, 360.0f, "2_motionBlur");
  el.props.setFloat("manualDirectional", 0.0f, 0.0f, 0.5f, "2_motionBlur");
  el.props.setFloat("manualZoom", 0.08f, -0.5f, 0.5f, "2_motionBlur");
  el.props.setFloat("manualSpin", 0.0f, -45.0f, 45.0f, "2_motionBlur");
  el.props.setFloat("trailDecayMs", 120.0f, 10.0f, 1000.0f, "2_motionBlur");
  el.props.setString("trailBlend", "Mix", "sel Mix Lighten Screen", "2_motionBlur");
}

bool needsTextTypographyUpgrade(const iota::model::Element& el) {
  return !el.props.contains("outlineWidth");
}

void upgradeTextTypography(iota::model::Element& el) {
  const auto defText = iota::model::createDefaultElement(iota::model::ElementType::Text);
  for (const auto& defItem : defText.props.items()) {
    if (!el.props.contains(defItem.key)) {
      el.props.items().push_back(defItem);
    }
  }
}

bool needsCompositionHdrUpgrade(const iota::model::Composition& comp) {
  return !comp.props.contains("hdrPipeline");
}

void upgradeCompositionHdr(iota::model::Composition& comp) {
  const auto defComp = iota::model::createDefaultComposition(0);
  for (const auto& defItem : defComp.props.items()) {
    if (defItem.entry.groupTag == "3_hdrPost" && !comp.props.contains(defItem.key)) {
      comp.props.items().push_back(defItem);
    }
  }
}

std::span<const InspectorPresetInfo> elementInspectorPresets(
    iota::model::ElementType type) noexcept {
  switch (type) {
    case iota::model::ElementType::Particles:
      return kParticlePresets;
    case iota::model::ElementType::Text:
    case iota::model::ElementType::StatText:
    case iota::model::ElementType::AppLogo:
      return kTextPresets;
    case iota::model::ElementType::ShakeEffect:
      return kShakePresets;
    case iota::model::ElementType::TwitchEffect:
      return kTwitchPresets;
    default:
      return {};
  }
}

bool applyElementInspectorPreset(iota::model::Element& el,
                                 std::string_view presetIdOrLabel,
                                 bool* outRequiresSimReset) {
  if (outRequiresSimReset) *outRequiresSimReset = false;
  switch (el.type) {
    case iota::model::ElementType::Particles: {
      const bool ok = applyParticlePreset(el, presetIdOrLabel);
      if (ok && outRequiresSimReset) *outRequiresSimReset = true;
      return ok;
    }
    case iota::model::ElementType::Text:
    case iota::model::ElementType::StatText:
    case iota::model::ElementType::AppLogo:
      return applyTextPreset(el, presetIdOrLabel);
    case iota::model::ElementType::ShakeEffect:
      return applyShakePreset(el, presetIdOrLabel);
    case iota::model::ElementType::TwitchEffect:
      return applyTwitchPreset(el, presetIdOrLabel);
    default:
      return false;
  }
}

std::span<const InspectorPresetInfo> compositionHdrPresets() noexcept {
  return kCompositionHdrPresets;
}

bool applyCompositionHdrPreset(iota::model::Composition& comp,
                               std::string_view presetIdOrLabel) {
  if (matchesPreset(kCompositionHdrPresets[0], presetIdOrLabel)) {
    upgradeCompositionHdr(comp);
    comp.props.setBool("hdrPipeline", false, "3_hdrPost", "b");
    comp.props.setString("tonemapMode", "None", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
    comp.props.setBool("bloomEnabled", false, "3_hdrPost", "b");
    comp.props.setFloat("exposureEv", 0.0f, -4.0f, 4.0f, "3_hdrPost");
    comp.props.setFloat("contrast", 1.0f, 0.5f, 2.0f, "3_hdrPost");
    comp.props.setFloat("saturation", 1.0f, 0.0f, 2.0f, "3_hdrPost");
    comp.props.setFloat("gamma", 1.0f, 0.4f, 2.5f, "3_hdrPost");
    comp.props.setFloat("vignette", 0.0f, 0.0f, 1.0f, "3_hdrPost");
    return true;
  }
  if (matchesPreset(kCompositionHdrPresets[1], presetIdOrLabel)) {
    upgradeCompositionHdr(comp);
    comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
    comp.props.setString("tonemapMode", "ACES", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
    comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
    comp.props.setFloat("bloomThreshold", 0.85f, 0.0f, 5.0f, "3_hdrPost");
    comp.props.setFloat("bloomSoftKnee", 0.55f, 0.0f, 1.0f, "3_hdrPost");
    comp.props.setFloat("bloomIntensity", 0.55f, 0.0f, 4.0f, "3_hdrPost");
    comp.props.setFloat("bloomRadius", 0.72f, 0.10f, 0.98f, "3_hdrPost");
    comp.props.setFloat("bloomAnamorphic", 0.0f, 0.0f, 1.0f, "3_hdrPost");
    comp.props.setFloat("contrast", 1.04f, 0.5f, 2.0f, "3_hdrPost");
    comp.props.setFloat("vignette", 0.18f, 0.0f, 1.0f, "3_hdrPost");
    return true;
  }
  if (matchesPreset(kCompositionHdrPresets[2], presetIdOrLabel)) {
    upgradeCompositionHdr(comp);
    comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
    comp.props.setString("tonemapMode", "AgX", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
    comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
    comp.props.setFloat("bloomThreshold", 0.65f, 0.0f, 5.0f, "3_hdrPost");
    comp.props.setFloat("bloomSoftKnee", 0.65f, 0.0f, 1.0f, "3_hdrPost");
    comp.props.setFloat("bloomIntensity", 0.80f, 0.0f, 4.0f, "3_hdrPost");
    comp.props.setFloat("bloomRadius", 0.78f, 0.10f, 0.98f, "3_hdrPost");
    comp.props.setFloat("bloomAnamorphic", 0.0f, 0.0f, 1.0f, "3_hdrPost");
    comp.props.setFloat("saturation", 1.12f, 0.0f, 2.0f, "3_hdrPost");
    return true;
  }
  if (matchesPreset(kCompositionHdrPresets[3], presetIdOrLabel)) {
    upgradeCompositionHdr(comp);
    comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
    comp.props.setString("tonemapMode", "ACES", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
    comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
    comp.props.setFloat("bloomThreshold", 0.95f, 0.0f, 5.0f, "3_hdrPost");
    comp.props.setFloat("bloomIntensity", 0.70f, 0.0f, 4.0f, "3_hdrPost");
    comp.props.setFloat("bloomRadius", 0.85f, 0.10f, 0.98f, "3_hdrPost");
    comp.props.setFloat("bloomAnamorphic", 0.90f, 0.0f, 1.0f, "3_hdrPost");
    comp.props.setColorArgb("bloomTint", {160, 210, 255, 255}, "crgb", "3_hdrPost");
    return true;
  }
  if (matchesPreset(kCompositionHdrPresets[4], presetIdOrLabel)) {
    upgradeCompositionHdr(comp);
    comp.props.setBool("hdrPipeline", true, "3_hdrPost", "b");
    comp.props.setString("tonemapMode", "PBRNeutral", "sel None ACES AgX PBRNeutral Reinhard", "3_hdrPost");
    comp.props.setBool("bloomEnabled", true, "3_hdrPost", "b");
    comp.props.setFloat("bloomThreshold", 0.75f, 0.0f, 5.0f, "3_hdrPost");
    comp.props.setFloat("bloomIntensity", 0.35f, 0.0f, 4.0f, "3_hdrPost");
    comp.props.setMVar("measureBloomIntensity",
                       iota::model::MVariableFloat{{{"SoundKeys1", 1.25f, 0.0f}}},
                       "mvarf 0.0 3.0",
                       "3_hdrPost");
    comp.props.setFloat("bloomRadius", 0.76f, 0.10f, 0.98f, "3_hdrPost");
    return true;
  }
  return false;
}

}  // namespace iota::editor_core
