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

#include <android/log.h>
#include <GLES3/gl3.h>
#include <jni.h>

#include "iota/audio/audio_decoder.hpp"
#include "iota/audio/audio_engine.hpp"
#include "iota/engine/scene_renderer.hpp"
#include "iota/engine/shader_params.hpp"
#include "iota/model/command_stack.hpp"
#include "iota/model/lrc_parser.hpp"
#include "iota/model/scene.hpp"
#include "iota/preset_io/preset_io.hpp"
#include "iota/rhi/webgl2_device.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr const char* kLogTag = "IotaAndroid";
#define IOTA_LOGI(...) __android_log_print(ANDROID_LOG_INFO, kLogTag, __VA_ARGS__)
#define IOTA_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, kLogTag, __VA_ARGS__)

constexpr const char* kPresentVert = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aCol;
layout(location = 2) in vec2 aUv;

uniform vec2 u_scale;

out vec2 vUv;

void main() {
  vUv = aUv;
  gl_Position = vec4(aPos.xy * u_scale, 0.0, 1.0);
}
)";

constexpr const char* kPresentFrag = R"(#version 450 core
precision highp float;

in vec2 vUv;
uniform sampler2D u_tex;

out vec4 fragColor;

void main() {
  fragColor = texture(u_tex, vUv);
}
)";

struct AndroidEngineState {
  std::mutex mutex;

  std::unique_ptr<iota::rhi::WebGl2RenderDevice> device;
  std::unique_ptr<iota::engine::SceneRenderer> renderer;
  std::unique_ptr<iota::audio::AudioEngine> audio;
  iota::rhi::ShaderHandle presentShader{};

  iota::model::Project project = iota::model::createStarterProject();
  iota::model::CommandStack commandStack{60};
  bool projectDirty = false;
  bool glReady = false;
  bool pendingProjectReset = false;
  bool pendingAssetInvalidate = false;
  bool playing = true;

  int surfaceWidth = 1280;
  int surfaceHeight = 720;
  int renderWidth = 1280;
  int renderHeight = 720;
  int maxRenderEdge = 1280;  // 1280 = 720p, 1920 = 1080p, 0 = Native surface resolution
  int targetFps = 60;        // 0 = uncapped, 30 or 60 = paced to reduce thermal throttling
  bool fxaaEnabled = false;  // Disabled by default on high-PPI mobile screens
  float precompScale = 0.75f;
  bool forceSdrTargets = false;
  int cubemapUpdateInterval = 6;
  int cubemapMaxFaceSize = 256;
  std::string shaderCacheDir;
  std::string lastLoggedError;
  std::vector<std::string> errorLog;

  std::chrono::steady_clock::time_point lastFrameTime{};
  std::chrono::steady_clock::time_point fpsWindowStart{};
  bool hasLastFrameTime = false;
  int fpsWindowFrames = 0;
  double totalTimeSec = 0.0;
  double fallbackPlayTimeSec = 0.0;
  float measuredFps = 0.0f;
  std::string gpuSummary;
};

AndroidEngineState gState;

void appendErrorLogLocked(const std::string& msg) {
  if (msg.empty()) return;
  if (!gState.errorLog.empty() && gState.errorLog.back() == msg) return;
  if (gState.errorLog.size() >= 30u) {
    gState.errorLog.erase(gState.errorLog.begin());
  }
  gState.errorLog.push_back(msg);
}

void computeRenderResolution(const iota::model::Project& project,
                             int surfW,
                             int surfH,
                             int maxEdge,
                             int& outRenderW,
                             int& outRenderH,
                             float& outScaleX,
                             float& outScaleY) {
  const int mainIdx = iota::model::resolveMainCompositionIndex(project);
  int projW = iota::model::effectiveCompositionWidth(project, mainIdx);
  int projH = iota::model::effectiveCompositionHeight(project, mainIdx);
  if (projW <= 0 || projH <= 0) {
    projW = 1920;
    projH = 1080;
  }

  const float projAspect = static_cast<float>(projW) / static_cast<float>(projH);
  const float surfAspect =
      (surfW > 0 && surfH > 0) ? (static_cast<float>(surfW) / static_cast<float>(surfH)) : projAspect;

  if (surfAspect > projAspect) {
    outScaleX = projAspect / surfAspect;
    outScaleY = 1.0f;
  } else {
    outScaleX = 1.0f;
    outScaleY = surfAspect / projAspect;
  }

  // Fit inside the physical surface viewport (preserving project aspect), capped by maxEdge when > 0.
  const int fittedW = (surfAspect > projAspect)
                          ? static_cast<int>(std::lround(static_cast<float>(surfH) * projAspect))
                          : surfW;
  const int fittedH = (surfAspect > projAspect)
                          ? surfH
                          : static_cast<int>(std::lround(static_cast<float>(surfW) / projAspect));

  const int cap = (maxEdge > 0) ? maxEdge : std::max(fittedW, fittedH);
  if (projAspect >= 1.0f) {
    outRenderW = std::max(320, std::min(fittedW, cap));
    outRenderH = std::max(180, static_cast<int>(std::lround(static_cast<float>(outRenderW) / projAspect)));
  } else {
    outRenderH = std::max(320, std::min(fittedH, cap));
    outRenderW = std::max(180, static_cast<int>(std::lround(static_cast<float>(outRenderH) * projAspect)));
  }
  outRenderW = (outRenderW + 1) & ~1;
  outRenderH = (outRenderH + 1) & ~1;
}

void loadSyntheticPulseTrackLocked() {
  if (!gState.audio) return;
  auto track = iota::audio::createSyntheticSineTrack(
      65.0f, 16.0, 44100, 0.45f, "65 Hz Synth Pulse");
  const double sr = static_cast<double>(track.sampleRate);
  for (size_t i = 0; i < track.monoPcm.size(); ++i) {
    const double t = static_cast<double>(i) / sr;
    const double beatPhase = std::fmod(t * (128.0 / 60.0), 1.0);
    const float env = static_cast<float>(std::exp(-beatPhase * 5.5));
    const float harmonic = 0.25f * std::sin(static_cast<float>(t * 2.0 * 3.14159265 * 220.0));
    const float s = (track.monoPcm[i] + harmonic) * (0.2f + 0.8f * env);
    track.monoPcm[i] = s;
    if (i * 2 + 1 < track.interleavedPcm.size()) {
      track.interleavedPcm[i * 2] = s;
      track.interleavedPcm[i * 2 + 1] = s;
    }
  }
  std::string audioErr;
  if (gState.audio->loadTrack(std::move(track), &audioErr)) {
    gState.audio->setVolume(0.0f);
    gState.audio->seekSeconds(0.0);
    gState.fallbackPlayTimeSec = 0.0;
    if (gState.playing) gState.audio->play();
  } else {
    IOTA_LOGE("Failed to load synthetic audio track: %s", audioErr.c_str());
  }
}

void ensureAudioInitializedLocked() {
  if (!gState.audio) {
    gState.audio = std::make_unique<iota::audio::AudioEngine>();
    loadSyntheticPulseTrackLocked();
  }
}

void shutdownGlLocked() {
  if (gState.device && static_cast<bool>(gState.presentShader)) {
    gState.device->destroyShader(gState.presentShader);
    gState.presentShader = {};
  }
  if (gState.renderer) {
    gState.renderer->shutdown();
    gState.renderer.reset();
  }
  if (gState.device) {
    gState.device->shutdown();
    gState.device.reset();
  }
  gState.glReady = false;
}

std::string prettifyKey(std::string_view key) {
  std::string raw(key);
  if (raw.rfind("u_", 0) == 0 && raw.size() > 2) {
    raw = raw.substr(2);
  }
  std::string out;
  out.reserve(raw.size() + 8);
  for (size_t i = 0; i < raw.size(); ++i) {
    const char c = raw[i];
    if (c == '_') {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
      continue;
    }
    if (i > 0 && std::isupper(static_cast<unsigned char>(c)) &&
        std::islower(static_cast<unsigned char>(raw[i - 1]))) {
      out.push_back(' ');
    }
    if (out.empty() || out.back() == ' ') {
      out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    } else {
      out.push_back(c);
    }
  }
  return out;
}

void parseTypeTagBounds(std::string_view tag,
                        std::string& outHead,
                        bool& outHasBounds,
                        float& outMin,
                        float& outMax) {
  outHead.clear();
  outHasBounds = false;
  outMin = 0.0f;
  outMax = 1.0f;
  std::istringstream iss{std::string(tag)};
  iss >> outHead;
  float a = 0.0f;
  float b = 1.0f;
  if (iss >> a >> b) {
    outHasBounds = true;
    outMin = std::min(a, b);
    outMax = std::max(a, b);
  }
}

bool shouldSkipPropKey(std::string_view key) {
  if (key.empty() || key[0] == '_') return true;
  if (key == "visible" || key == "fragmentShader" || key == "vertexShader" ||
      key == "shaderCode" || key == "displacementFields" || key == "meshObjData") {
    return true;
  }
  return false;
}

std::string prettifyGroup(std::string_view groupTag) {
  std::string raw(groupTag);
  // Strip leading numeric sort prefix like "0_", "1_", "2_"
  if (raw.size() >= 2 && std::isdigit(static_cast<unsigned char>(raw[0])) && raw[1] == '_') {
    raw = raw.substr(2);
  }
  if (raw.empty()) return "General";
  return prettifyKey(raw);
}

nlohmann::json serializeElementProps(const iota::model::Element& el,
                                     const iota::model::Project& project) {
  nlohmann::json propsJson = nlohmann::json::array();

  for (const auto& item : el.props.items()) {
    const std::string& key = item.key;
    const auto& entry = item.entry;
    if (shouldSkipPropKey(key)) continue;

    const auto parsed = iota::model::parseTypeTag(entry.typeTag);
    std::string head;
    bool hasBounds = false;
    float minVal = 0.0f;
    float maxVal = 1.0f;
    parseTypeTagBounds(entry.typeTag, head, hasBounds, minVal, maxVal);
    if (parsed.hasBounds) {
      hasBounds = true;
      minVal = parsed.minVal;
      maxVal = parsed.maxVal;
    }

    const std::string label =
        (entry.hint.has_value() && !entry.hint->empty()) ? *entry.hint : prettifyKey(key);
    const std::string groupName = prettifyGroup(entry.groupTag);

    if (head == "b" || head == "pb" || std::holds_alternative<bool>(entry.value)) {
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "bool"},
          {"group", groupName},
          {"boolVal", el.props.getBool(key, false)},
      });
    } else if (head == "crgba" || head == "crgb" || head == "crgb_hl") {
      const auto c = el.props.getColorArgb(key, {255, 255, 255, 255});
      const uint32_t argb = (static_cast<uint32_t>(c.a) << 24) |
                            (static_cast<uint32_t>(c.r) << 16) |
                            (static_cast<uint32_t>(c.g) << 8) |
                            static_cast<uint32_t>(c.b);
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "color"},
          {"group", groupName},
          {"colorVal", static_cast<int32_t>(argb)},
      });
    } else if (head == "f2") {
      const auto v2 = el.props.getVec2(key, {0.5f, 0.5f});
      if (!hasBounds) {
        minVal = std::min(-1.0f, std::min(v2.x, v2.y));
        maxVal = std::max(1.0f, std::max(v2.x, v2.y) * 2.0f);
      }
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "vec2"},
          {"group", groupName},
          {"vec2X", v2.x},
          {"vec2Y", v2.y},
          {"min", minVal},
          {"max", maxVal},
      });
    } else if (head == "sel" || head == "i_blend" || head == "i_scale" ||
               (head == "_child" && !parsed.choices.empty())) {
      nlohmann::json choices = nlohmann::json::array();
      std::string curVal = el.props.getString(key, "");
      if (head == "i_blend") {
        static constexpr const char* kBlends[] = {
            "Alpha", "PreMulAlpha", "Screen", "Add", "AddAlpha",
            "Multiply", "Overlay", "SoftLight", "HardLight", "ColorDodge",
            "Difference", "Exclusion", "Subtract", "Lighten", "Darken"
        };
        for (const char* b : kBlends) choices.push_back(b);
        if (curVal.empty()) {
          curVal = std::string(iota::core::blendModeToString(
              static_cast<iota::core::BlendMode>(el.props.getInt(key, 0))));
        }
      } else if (head == "i_scale" && parsed.choices.empty()) {
        choices = {"Stretch", "Fit", "Fill"};
      } else {
        for (const auto& ch : parsed.choices) choices.push_back(ch);
      }
      if (curVal.empty() && !choices.empty()) curVal = choices[0].get<std::string>();
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "select"},
          {"group", groupName},
          {"stringVal", curVal},
          {"choices", std::move(choices)},
      });
    } else if (head == "txt" || head == "ptxt") {
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "text"},
          {"group", groupName},
          {"stringVal", el.props.getString(key, "")},
      });
    } else if (head == "img" || head == "pimg" || head == "asset" || head == "passet") {
      nlohmann::json choices = nlohmann::json::array();
      for (const auto& ch : parsed.choices) choices.push_back(ch);
      for (const auto& [assetName, _] : project.localAssets) {
        choices.push_back("local:" + assetName);
      }
      for (size_t ci = 0; ci < project.compositions.size(); ++ci) {
        const auto& c = project.compositions[ci];
        if (!c.id.empty()) {
          choices.push_back("comp:" + c.id);
        }
      }
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "asset"},
          {"group", groupName},
          {"stringVal", el.props.getString(key, "")},
          {"choices", std::move(choices)},
      });
    } else if (head == "i") {
      const int v = el.props.getInt(key, 0);
      if (!hasBounds) {
        minVal = 0.0f;
        maxVal = std::max(10.0f, static_cast<float>(std::abs(v) * 2));
      }
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "int"},
          {"group", groupName},
          {"intVal", v},
          {"min", minVal},
          {"max", maxVal},
      });
    } else if (head == "mvarf2") {
      const auto mv = el.props.getMVar(key);
      const float vx = mv.slots.empty() ? 0.0f : mv.slots[0].a;
      const float vy = mv.slots.empty() ? 0.0f : mv.slots[0].b;
      if (!hasBounds) {
        minVal = std::min(-1.0f, std::min(vx, vy));
        maxVal = std::max(1.0f, std::max(vx, vy) * 2.0f);
      }
      if (maxVal <= minVal) maxVal = minVal + 1.0f;
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "vec2"},
          {"group", groupName},
          {"vec2X", vx},
          {"vec2Y", vy},
          {"min", minVal},
          {"max", maxVal},
      });
    } else if (head == "mvarf") {
      const auto mv = el.props.getMVar(key);
      const float v = mv.slots.empty() ? 0.0f : mv.slots[0].a;
      std::string measureWhat = "Constant";
      float measureAmount = 0.0f;
      if (mv.slots.size() >= 2 && mv.slots[1].measureWhat != "Nothing" &&
          mv.slots[1].measureWhat != "Constant") {
        measureWhat = mv.slots[1].measureWhat;
        measureAmount = mv.slots[1].a;
      } else if (!mv.slots.empty() && mv.slots[0].measureWhat != "Nothing" &&
                 mv.slots[0].measureWhat != "Constant") {
        measureWhat = mv.slots[0].measureWhat;
        measureAmount = mv.slots[0].a;
      }
      if (!hasBounds) {
        minVal = (v < 0.0f) ? (v * 2.0f) : 0.0f;
        maxVal = std::max(1.0f, std::abs(v) * 2.0f);
      }
      if (maxVal <= minVal) maxVal = minVal + 1.0f;
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "mvarf"},
          {"group", groupName},
          {"floatVal", v},
          {"measureWhat", measureWhat},
          {"measureAmount", measureAmount},
          {"min", minVal},
          {"max", maxVal},
      });
    } else if (head == "f" || head == "f_r") {
      const float v = el.props.getFloat(key, 0.0f);
      if (!hasBounds) {
        minVal = (v < 0.0f) ? (v * 2.0f) : 0.0f;
        maxVal = std::max(1.0f, std::abs(v) * 2.0f);
      }
      if (maxVal <= minVal) maxVal = minVal + 1.0f;
      propsJson.push_back({
          {"key", key},
          {"label", label},
          {"kind", "float"},
          {"group", groupName},
          {"floatVal", v},
          {"min", minVal},
          {"max", maxVal},
      });
    }
  }
  return propsJson;
}

iota::model::Element* findTargetElementLocked(int compIdx, int elemIdx, int effectIdx) {
  if (compIdx < 0 || compIdx >= static_cast<int>(gState.project.compositions.size())) {
    return nullptr;
  }
  auto& comp = gState.project.compositions[static_cast<size_t>(compIdx)];
  if (elemIdx == -1) {
    if (effectIdx >= 0 && effectIdx < static_cast<int>(comp.effects.size())) {
      return &comp.effects[static_cast<size_t>(effectIdx)];
    }
    return nullptr;
  }
  if (elemIdx < 0 || elemIdx >= static_cast<int>(comp.elements.size())) {
    return nullptr;
  }
  auto& el = comp.elements[static_cast<size_t>(elemIdx)];
  if (effectIdx >= 0) {
    if (effectIdx < static_cast<int>(el.effects.size())) {
      return &el.effects[static_cast<size_t>(effectIdx)];
    }
    return nullptr;
  }
  return &el;
}

void syncAllCustomShadersLocked() {
  for (auto& comp : gState.project.compositions) {
    for (auto& el : comp.elements) {
      if (el.type == iota::model::ElementType::CustomShader) {
        const std::string code = el.props.getString("fragmentShader", "");
        if (!code.empty()) {
          const auto specs = iota::engine::parseShaderParamAnnotations(code);
          iota::engine::syncShaderParamsToElementProps(el, specs);
        }
      }
      for (auto& fx : el.effects) {
        if (fx.type == iota::model::ElementType::CustomShader) {
          const std::string code = fx.props.getString("fragmentShader", "");
          if (!code.empty()) {
            const auto specs = iota::engine::parseShaderParamAnnotations(code);
            iota::engine::syncShaderParamsToElementProps(fx, specs);
          }
        }
      }
    }
    for (auto& fx : comp.effects) {
      if (fx.type == iota::model::ElementType::CustomShader) {
        const std::string code = fx.props.getString("fragmentShader", "");
        if (!code.empty()) {
          const auto specs = iota::engine::parseShaderParamAnnotations(code);
          iota::engine::syncShaderParamsToElementProps(fx, specs);
        }
      }
    }
  }
}

}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeInit(JNIEnv* /*env*/, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);

  shutdownGlLocked();
  ensureAudioInitializedLocked();

  gState.device = std::make_unique<iota::rhi::WebGl2RenderDevice>();
  if (!gState.shaderCacheDir.empty()) {
    gState.device->setShaderCacheDirectory(gState.shaderCacheDir);
  }
  std::string err;
  if (!gState.device->initialize(&err)) {
    IOTA_LOGE("WebGl2RenderDevice::initialize failed: %s", err.c_str());
    appendErrorLogLocked("GLES init: " + err);
    shutdownGlLocked();
    return JNI_FALSE;
  }

  const auto info = gState.device->gpuDeviceInfo();
  gState.gpuSummary = info.rendererName + " (" + info.apiVersion + ")";
  IOTA_LOGI("GLES Device ready: %s | vendor=%s",
            gState.gpuSummary.c_str(),
            info.vendorName.c_str());

  gState.presentShader = gState.device->createShader(kPresentVert, kPresentFrag, &err);
  if (!gState.presentShader) {
    IOTA_LOGE("Present shader compilation failed: %s", err.c_str());
    appendErrorLogLocked("Present shader: " + err);
    shutdownGlLocked();
    return JNI_FALSE;
  }

  gState.renderer = std::make_unique<iota::engine::SceneRenderer>();
  if (!gState.renderer->initialize(gState.device.get(), &err)) {
    IOTA_LOGE("SceneRenderer::initialize failed: %s", err.c_str());
    appendErrorLogLocked("SceneRenderer init: " + err);
    shutdownGlLocked();
    return JNI_FALSE;
  }

  gState.glReady = true;
  gState.pendingProjectReset = true;
  gState.hasLastFrameTime = false;
  return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeResize(JNIEnv* /*env*/,
                                                   jobject /*thiz*/,
                                                   jint width,
                                                   jint height) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.surfaceWidth = std::max(1, static_cast<int>(width));
  gState.surfaceHeight = std::max(1, static_cast<int>(height));
  IOTA_LOGI("Surface resized: %dx%d", gState.surfaceWidth, gState.surfaceHeight);
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetRenderQuality(JNIEnv* /*env*/,
                                                             jobject /*thiz*/,
                                                             jint maxEdge) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.maxRenderEdge = std::max(0, static_cast<int>(maxEdge));
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPerfOptions(JNIEnv* /*env*/,
                                                           jobject /*thiz*/,
                                                           jint targetFps,
                                                           jboolean fxaa,
                                                           jfloat precompScale,
                                                           jboolean forceSdr,
                                                           jint cubemapInterval,
                                                           jint cubemapMaxFace) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.targetFps = std::clamp(static_cast<int>(targetFps), 0, 240);
  gState.fxaaEnabled = (fxaa == JNI_TRUE);
  gState.precompScale = std::clamp(static_cast<float>(precompScale), 0.25f, 1.0f);
  gState.forceSdrTargets = (forceSdr == JNI_TRUE);
  gState.cubemapUpdateInterval = std::clamp(static_cast<int>(cubemapInterval), 1, 60);
  gState.cubemapMaxFaceSize = std::max(0, static_cast<int>(cubemapMaxFace));
}

JNIEXPORT jfloatArray JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeRenderFrame(JNIEnv* env, jobject /*thiz*/) {
  float telemetry[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  const auto frameStart = std::chrono::steady_clock::now();
  int frameCapFps = 0;

  {
    std::lock_guard<std::mutex> lock(gState.mutex);
    frameCapFps = gState.targetFps;
    if (!gState.glReady || !gState.device || !gState.renderer || !gState.audio) {
      jfloatArray arr = env->NewFloatArray(8);
      if (arr) env->SetFloatArrayRegion(arr, 0, 8, telemetry);
      return arr;
    }

    if (gState.pendingProjectReset) {
      gState.renderer->invalidateLocalAssets();
      gState.renderer->resetSimulation();
      gState.pendingProjectReset = false;
      gState.pendingAssetInvalidate = false;
      gState.hasLastFrameTime = false;
      gState.fpsWindowFrames = 0;
      gState.measuredFps = 0.0f;
    } else if (gState.pendingAssetInvalidate) {
      gState.renderer->invalidateLocalAssets();
      gState.pendingAssetInvalidate = false;
    }

    const auto now = std::chrono::steady_clock::now();
    float dt = 1.0f / 60.0f;
    if (gState.hasLastFrameTime) {
      const double elapsed =
          std::chrono::duration<double>(now - gState.lastFrameTime).count();
      dt = static_cast<float>(std::clamp(elapsed, 1.0 / 240.0, 0.1));
      gState.fpsWindowFrames++;
      const double windowElapsed =
          std::chrono::duration<double>(now - gState.fpsWindowStart).count();
      if (windowElapsed >= 0.5) {
        gState.measuredFps = static_cast<float>(
            static_cast<double>(gState.fpsWindowFrames) / windowElapsed);
        gState.fpsWindowStart = now;
        gState.fpsWindowFrames = 0;
      } else if (gState.measuredFps <= 0.0f && elapsed > 1e-5) {
        gState.measuredFps = static_cast<float>(1.0 / elapsed);
      }
    } else {
      gState.fpsWindowStart = now;
      gState.fpsWindowFrames = 0;
    }
    gState.lastFrameTime = now;
    gState.hasLastFrameTime = true;
    gState.totalTimeSec += dt;

    const double dur = gState.audio->durationSeconds();
    double playTime = gState.fallbackPlayTimeSec;
    if (gState.audio->hasTrack() && gState.audio->isAudioDeviceReady()) {
      playTime = gState.audio->currentTimeSeconds();
      if (gState.playing && dur > 0.1 && playTime >= dur - 0.02) {
        gState.audio->seekSeconds(0.0);
        gState.audio->play();
        playTime = 0.0;
      }
      gState.fallbackPlayTimeSec = playTime;
    } else if (gState.playing) {
      gState.fallbackPlayTimeSec += dt;
      if (dur > 0.1 && gState.fallbackPlayTimeSec >= dur) {
        gState.fallbackPlayTimeSec = std::fmod(gState.fallbackPlayTimeSec, dur);
      }
      playTime = gState.fallbackPlayTimeSec;
    }

    int renderW = 1280;
    int renderH = 720;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    computeRenderResolution(gState.project,
                            gState.surfaceWidth,
                            gState.surfaceHeight,
                            gState.maxRenderEdge,
                            renderW,
                            renderH,
                            scaleX,
                            scaleY);
    gState.renderWidth = renderW;
    gState.renderHeight = renderH;

    iota::engine::FrameTiming timing;
    timing.dt = dt;
    timing.totalTimeSec = gState.totalTimeSec;
    timing.playAccumTimeSec = playTime;
    timing.isExporting = false;
    timing.fxaaEnabled = gState.fxaaEnabled;
    timing.fpsStat = gState.measuredFps;
    timing.precompResolutionScale = gState.precompScale;
    timing.cubemapUpdateInterval = gState.cubemapUpdateInterval;
    timing.cubemapMaxFaceSize = gState.cubemapMaxFaceSize;
    timing.forceSdrTargets = gState.forceSdrTargets;

    iota::engine::RenderFrameStats stats;
    gState.device->beginFrame();
    const auto finalRt = gState.renderer->renderFrame(
        gState.project, *gState.audio, timing, renderW, renderH, {}, &stats);
    if (!stats.lastError.empty() && stats.lastError != gState.lastLoggedError) {
      gState.lastLoggedError = stats.lastError;
      appendErrorLogLocked(stats.lastError);
      IOTA_LOGE("SceneRenderer error: %s", stats.lastError.c_str());
    }

    gState.device->bindRenderTarget({}, gState.surfaceWidth, gState.surfaceHeight);
    gState.device->setScissor(false);
    gState.device->setBlendMode(iota::core::BlendMode::Opaque);
    gState.device->clear(0.035f, 0.043f, 0.058f, 1.0f);

    const auto colorTex = gState.device->renderTargetColorTexture(finalRt);
    if (static_cast<bool>(colorTex) && static_cast<bool>(gState.presentShader)) {
      gState.device->useShader(gState.presentShader);
      gState.device->setUniformVec2(gState.presentShader, "u_scale", scaleX, scaleY);
      gState.device->setUniformInt(gState.presentShader, "u_tex", 0);
      gState.device->bindTexture(0, colorTex);
      gState.device->drawFullscreenQuad();
    }
    gState.device->endFrame();

    telemetry[0] = gState.measuredFps;
    telemetry[1] = static_cast<float>(stats.activeParticles);
    telemetry[2] = static_cast<float>(stats.drawCalls);
    telemetry[3] = static_cast<float>(playTime);
    telemetry[4] = static_cast<float>(dur);
    telemetry[5] = gState.playing ? 1.0f : 0.0f;
    telemetry[6] = static_cast<float>(renderW);
    telemetry[7] = static_cast<float>(renderH);
  }

  // Optional FPS cap outside the mutex to prevent thermal throttling on 120 Hz mobile displays.
  if (frameCapFps > 0) {
    const auto targetDur = std::chrono::microseconds(1000000 / frameCapFps);
    const auto deadline = frameStart + targetDur;
    const auto afterRender = std::chrono::steady_clock::now();
    if (afterRender < deadline) {
      std::this_thread::sleep_until(deadline);
    }
  }

  jfloatArray arr = env->NewFloatArray(8);
  if (arr) {
    env->SetFloatArrayRegion(arr, 0, 8, telemetry);
  }
  return arr;
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeLoadProjectBytes(JNIEnv* env,
                                                             jobject /*thiz*/,
                                                             jbyteArray bytes) {
  if (!bytes) {
    return env->NewStringUTF("Empty project buffer");
  }
  const jsize len = env->GetArrayLength(bytes);
  std::vector<uint8_t> buf(static_cast<size_t>(len));
  env->GetByteArrayRegion(bytes, 0, len, reinterpret_cast<jbyte*>(buf.data()));

  std::string err;
  auto loaded = iota::preset_io::loadProjectFromMemory(
      std::span<const uint8_t>(buf.data(), buf.size()), &err);
  if (!loaded.has_value()) {
    IOTA_LOGE("loadProjectFromMemory failed: %s", err.c_str());
    return env->NewStringUTF(err.empty() ? "Failed to parse project" : err.c_str());
  }

  size_t compCount = 0;
  {
    std::lock_guard<std::mutex> lock(gState.mutex);
    gState.project = std::move(*loaded);
    syncAllCustomShadersLocked();
    gState.commandStack.clear(gState.project);
    gState.projectDirty = false;
    gState.pendingProjectReset = true;
    compCount = gState.project.compositions.size();
  }
  IOTA_LOGI("Loaded project (%zu bytes, %zu compositions)", buf.size(), compCount);
  return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeLoadAudioFile(JNIEnv* env,
                                                          jobject /*thiz*/,
                                                          jstring path) {
  if (!path) {
    return env->NewStringUTF("Null audio path");
  }
  const char* chars = env->GetStringUTFChars(path, nullptr);
  std::string pathStr = chars ? chars : "";
  env->ReleaseStringUTFChars(path, chars);

  std::lock_guard<std::mutex> lock(gState.mutex);
  ensureAudioInitializedLocked();
  std::string err;
  if (!gState.audio->loadFile(pathStr, &err)) {
    IOTA_LOGE("AudioEngine::loadFile(%s) failed: %s", pathStr.c_str(), err.c_str());
    return env->NewStringUTF(err.empty() ? "Failed to decode audio" : err.c_str());
  }
  gState.audio->setVolume(1.0f);
  gState.audio->seekSeconds(0.0);
  gState.fallbackPlayTimeSec = 0.0;
  if (gState.playing) {
    gState.audio->play();
  }
  IOTA_LOGI("Loaded audio file: %s (%.1fs)", pathStr.c_str(), gState.audio->durationSeconds());
  return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeLoadAudioPcm(JNIEnv* env,
                                                         jobject /*thiz*/,
                                                         jfloatArray pcmArray,
                                                         jint sampleRate,
                                                         jint channels,
                                                         jstring title) {
  if (!pcmArray || sampleRate <= 0 || channels <= 0) {
    return env->NewStringUTF("Invalid PCM audio buffer");
  }
  const jsize len = env->GetArrayLength(pcmArray);
  if (len <= 0) {
    return env->NewStringUTF("Empty PCM buffer");
  }

  iota::audio::AudioTrackData track;
  track.sampleRate = static_cast<int>(sampleRate);
  track.channels = static_cast<int>(channels);
  if (title) {
    const char* tChars = env->GetStringUTFChars(title, nullptr);
    if (tChars) track.title = tChars;
    env->ReleaseStringUTFChars(title, tChars);
  }
  track.interleavedPcm.resize(static_cast<size_t>(len));
  env->GetFloatArrayRegion(pcmArray, 0, len, track.interleavedPcm.data());
  iota::audio::rebuildMonoAndDuration(track);

  std::lock_guard<std::mutex> lock(gState.mutex);
  ensureAudioInitializedLocked();
  std::string err;
  if (!gState.audio->loadTrack(std::move(track), &err)) {
    IOTA_LOGE("AudioEngine::loadTrack(PCM) failed: %s", err.c_str());
    return env->NewStringUTF(err.empty() ? "Failed to load PCM audio" : err.c_str());
  }
  gState.audio->setVolume(1.0f);
  gState.audio->seekSeconds(0.0);
  gState.fallbackPlayTimeSec = 0.0;
  if (gState.playing) {
    gState.audio->play();
  }
  IOTA_LOGI("Loaded MediaCodec PCM audio: %.1fs @ %d Hz",
            gState.audio->durationSeconds(),
            static_cast<int>(sampleRate));
  return env->NewStringUTF("");
}

JNIEXPORT jlong JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeLoadAudioPcmBegin(JNIEnv* env,
                                                              jobject /*thiz*/,
                                                              jfloatArray pcmArray,
                                                              jint sampleRate,
                                                              jint channels,
                                                              jstring title) {
  if (!pcmArray || sampleRate <= 0 || channels <= 0) {
    return -1;
  }
  const jsize len = env->GetArrayLength(pcmArray);
  if (len <= 0) {
    return -1;
  }

  iota::audio::AudioTrackData track;
  track.sampleRate = static_cast<int>(sampleRate);
  track.channels = static_cast<int>(channels);
  if (title) {
    const char* tChars = env->GetStringUTFChars(title, nullptr);
    if (tChars) track.title = tChars;
    env->ReleaseStringUTFChars(title, tChars);
  }
  track.interleavedPcm.resize(static_cast<size_t>(len));
  env->GetFloatArrayRegion(pcmArray, 0, len, track.interleavedPcm.data());
  iota::audio::rebuildMonoAndDuration(track);

  std::lock_guard<std::mutex> lock(gState.mutex);
  ensureAudioInitializedLocked();
  std::string err;
  if (!gState.audio->loadTrack(std::move(track), &err)) {
    IOTA_LOGE("AudioEngine::loadTrack(PCM begin) failed: %s", err.c_str());
    return -1;
  }
  gState.audio->setVolume(1.0f);
  gState.audio->seekSeconds(0.0);
  gState.fallbackPlayTimeSec = 0.0;
  if (gState.playing) {
    gState.audio->play();
  }
  const uint64_t rev = gState.audio->trackRevision();
  IOTA_LOGI("Streaming MediaCodec PCM started: %.1fs @ %d Hz (rev=%llu)",
            gState.audio->durationSeconds(),
            static_cast<int>(sampleRate),
            static_cast<unsigned long long>(rev));
  return static_cast<jlong>(rev);
}

JNIEXPORT jboolean JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeAppendAudioPcmChunk(JNIEnv* env,
                                                                jobject /*thiz*/,
                                                                jfloatArray pcmArray,
                                                                jlong expectedRevision) {
  if (!pcmArray || expectedRevision < 0) {
    return JNI_FALSE;
  }
  const jsize len = env->GetArrayLength(pcmArray);
  if (len < 2) {
    return JNI_FALSE;
  }
  std::vector<float> chunk(static_cast<size_t>(len));
  env->GetFloatArrayRegion(pcmArray, 0, len, chunk.data());

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (!gState.audio) {
    return JNI_FALSE;
  }
  const bool ok = gState.audio->appendStereoPcmChunk(
      chunk.data(), chunk.size(), static_cast<uint64_t>(expectedRevision));
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPlaying(JNIEnv* /*env*/,
                                                       jobject /*thiz*/,
                                                       jboolean playing) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.playing = (playing == JNI_TRUE);
  if (gState.audio && gState.audio->hasTrack()) {
    if (gState.playing) {
      gState.audio->play();
    } else {
      gState.audio->pause();
    }
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSeek(JNIEnv* /*env*/,
                                                 jobject /*thiz*/,
                                                 jdouble timeSec) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  const double clamped = std::max(0.0, static_cast<double>(timeSec));
  gState.fallbackPlayTimeSec = clamped;
  if (gState.audio && gState.audio->hasTrack()) {
    gState.audio->seekSeconds(clamped);
  }
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeGetSceneJson(JNIEnv* env, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  syncAllCustomShadersLocked();

  nlohmann::json root;
  root["mainCompIndex"] = iota::model::resolveMainCompositionIndex(gState.project);
  nlohmann::json comps = nlohmann::json::array();

  for (size_t ci = 0; ci < gState.project.compositions.size(); ++ci) {
    const auto& comp = gState.project.compositions[ci];
    nlohmann::json cJson;
    cJson["index"] = static_cast<int>(ci);
    cJson["name"] = comp.displayName.empty() ? ("Comp " + std::to_string(ci + 1)) : comp.displayName;
    nlohmann::json layers = nlohmann::json::array();

    for (size_t ei = 0; ei < comp.elements.size(); ++ei) {
      const auto& el = comp.elements[ei];
      const std::string fallbackName = std::string(iota::model::elementTypeToString(el.type));
      layers.push_back({
          {"elemIndex", static_cast<int>(ei)},
          {"effectIndex", -1},
          {"name", el.displayName.empty() ? fallbackName : el.displayName},
          {"type", fallbackName},
          {"visible", el.props.getBool("visible", true)},
          {"props", serializeElementProps(el, gState.project)},
      });
      for (size_t fi = 0; fi < el.effects.size(); ++fi) {
        const auto& fx = el.effects[fi];
        const std::string fxType = std::string(iota::model::elementTypeToString(fx.type));
        layers.push_back({
            {"elemIndex", static_cast<int>(ei)},
            {"effectIndex", static_cast<int>(fi)},
            {"name", "↳ " + (fx.displayName.empty() ? fxType : fx.displayName)},
            {"type", fxType},
            {"visible", fx.props.getBool("visible", true)},
            {"props", serializeElementProps(fx, gState.project)},
        });
      }
    }
    for (size_t fi = 0; fi < comp.effects.size(); ++fi) {
      const auto& fx = comp.effects[fi];
      const std::string fxType = std::string(iota::model::elementTypeToString(fx.type));
      layers.push_back({
          {"elemIndex", -1},
          {"effectIndex", static_cast<int>(fi)},
          {"name", "FX: " + (fx.displayName.empty() ? fxType : fx.displayName)},
          {"type", fxType},
          {"visible", fx.props.getBool("visible", true)},
          {"props", serializeElementProps(fx, gState.project)},
      });
    }

    cJson["layers"] = std::move(layers);
    comps.push_back(std::move(cJson));
  }

  root["compositions"] = std::move(comps);
  const std::string serialized = root.dump();
  return env->NewStringUTF(serialized.c_str());
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetLayerVisible(JNIEnv* /*env*/,
                                                            jobject /*thiz*/,
                                                            jint compIdx,
                                                            jint elemIdx,
                                                            jint effectIdx,
                                                            jboolean visible) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    el->props.setBool("visible", visible == JNI_TRUE);
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPropertyFloat(JNIEnv* env,
                                                             jobject /*thiz*/,
                                                             jint compIdx,
                                                             jint elemIdx,
                                                             jint effectIdx,
                                                             jstring key,
                                                             jfloat value) {
  if (!key) return;
  const char* kChars = env->GetStringUTFChars(key, nullptr);
  std::string keyStr = kChars ? kChars : "";
  env->ReleaseStringUTFChars(key, kChars);

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    if (auto* entry = el->props.find(keyStr)) {
      std::string head;
      bool hasBounds = false;
      float minVal = 0.0f;
      float maxVal = 1.0f;
      parseTypeTagBounds(entry->typeTag, head, hasBounds, minVal, maxVal);
      if (head == "mvarf") {
        auto mv = el->props.getMVar(keyStr);
        if (mv.slots.empty()) {
          mv = iota::model::MVariableFloat::constant(value);
        } else {
          mv.slots[0].a = value;
          mv.slots[0].b = value;
        }
        el->props.setMVar(keyStr, mv, entry->typeTag, entry->groupTag);
      } else if (!hasBounds) {
        entry->value = static_cast<double>(value);
      } else if (head == "f_r") {
        entry->value = static_cast<double>(std::clamp(value, minVal, maxVal));
      } else {
        el->props.setFloat(keyStr, value, minVal, maxVal, entry->groupTag);
      }
    } else {
      el->props.setFloat(keyStr, value);
    }
    gState.projectDirty = true;
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPropertyInt(JNIEnv* env,
                                                           jobject /*thiz*/,
                                                           jint compIdx,
                                                           jint elemIdx,
                                                           jint effectIdx,
                                                           jstring key,
                                                           jint value) {
  if (!key) return;
  const char* kChars = env->GetStringUTFChars(key, nullptr);
  std::string keyStr = kChars ? kChars : "";
  env->ReleaseStringUTFChars(key, kChars);

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    if (auto* entry = el->props.find(keyStr)) {
      std::string head;
      bool hasBounds = false;
      float minVal = 0.0f;
      float maxVal = 100.0f;
      parseTypeTagBounds(entry->typeTag, head, hasBounds, minVal, maxVal);
      if (!hasBounds) {
        entry->value = static_cast<int64_t>(value);
      } else {
        el->props.setInt(keyStr,
                         static_cast<int>(value),
                         static_cast<int>(minVal),
                         static_cast<int>(maxVal),
                         entry->groupTag,
                         head.empty() ? "i" : head);
      }
    } else {
      el->props.setInt(keyStr, static_cast<int>(value));
    }
    gState.projectDirty = true;
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPropertyBool(JNIEnv* env,
                                                            jobject /*thiz*/,
                                                            jint compIdx,
                                                            jint elemIdx,
                                                            jint effectIdx,
                                                            jstring key,
                                                            jboolean value) {
  if (!key) return;
  const char* kChars = env->GetStringUTFChars(key, nullptr);
  std::string keyStr = kChars ? kChars : "";
  env->ReleaseStringUTFChars(key, kChars);

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    el->props.setBool(keyStr, value == JNI_TRUE);
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPropertyColor(JNIEnv* env,
                                                             jobject /*thiz*/,
                                                             jint compIdx,
                                                             jint elemIdx,
                                                             jint effectIdx,
                                                             jstring key,
                                                             jint argb) {
  if (!key) return;
  const char* kChars = env->GetStringUTFChars(key, nullptr);
  std::string keyStr = kChars ? kChars : "";
  env->ReleaseStringUTFChars(key, kChars);

  const uint32_t u = static_cast<uint32_t>(argb);
  const iota::core::ColorRgba rgba{
      static_cast<uint8_t>((u >> 16) & 0xFFu),
      static_cast<uint8_t>((u >> 8) & 0xFFu),
      static_cast<uint8_t>(u & 0xFFu),
      static_cast<uint8_t>((u >> 24) & 0xFFu),
  };

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    std::string tag = "crgba";
    std::string group = "1_appearance";
    if (auto* entry = el->props.find(keyStr)) {
      if (!entry->typeTag.empty()) tag = entry->typeTag;
      if (!entry->groupTag.empty()) group = entry->groupTag;
    }
    el->props.setColorArgb(keyStr, rgba, tag, group);
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPropertyVec2(JNIEnv* env,
                                                            jobject /*thiz*/,
                                                            jint compIdx,
                                                            jint elemIdx,
                                                            jint effectIdx,
                                                            jstring key,
                                                            jfloat x,
                                                            jfloat y) {
  if (!key) return;
  const char* kChars = env->GetStringUTFChars(key, nullptr);
  std::string keyStr = kChars ? kChars : "";
  env->ReleaseStringUTFChars(key, kChars);

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    std::string group = "0_general";
    float minVal = -1.0f;
    float maxVal = 1.0f;
    if (auto* entry = el->props.find(keyStr)) {
      group = entry->groupTag;
      const auto parsed = iota::model::parseTypeTag(entry->typeTag);
      if (parsed.tag == iota::model::PropertyTypeTag::MVarVec2f) {
        auto mv = el->props.getMVar(keyStr);
        if (mv.slots.empty()) {
          mv.slots.push_back({"Constant", x, y});
        } else {
          mv.slots[0].a = x;
          mv.slots[0].b = y;
        }
        el->props.setMVar(keyStr, mv, entry->typeTag, entry->groupTag);
        gState.projectDirty = true;
        return;
      }
      if (parsed.hasBounds) {
        minVal = parsed.minVal;
        maxVal = parsed.maxVal;
      }
    }
    el->props.setVec2(keyStr, {x, y}, minVal, maxVal, group);
    gState.projectDirty = true;
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPropertyString(JNIEnv* env,
                                                              jobject /*thiz*/,
                                                              jint compIdx,
                                                              jint elemIdx,
                                                              jint effectIdx,
                                                              jstring key,
                                                              jstring value) {
  if (!key || !value) return;
  const char* kChars = env->GetStringUTFChars(key, nullptr);
  const char* vChars = env->GetStringUTFChars(value, nullptr);
  std::string keyStr = kChars ? kChars : "";
  std::string valStr = vChars ? vChars : "";
  env->ReleaseStringUTFChars(key, kChars);
  env->ReleaseStringUTFChars(value, vChars);

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    std::string tag = "txt";
    std::string group = "0_general";
    if (auto* entry = el->props.find(keyStr)) {
      if (!entry->typeTag.empty()) tag = entry->typeTag;
      if (!entry->groupTag.empty()) group = entry->groupTag;
    }
    el->props.setString(keyStr, valStr, tag, group);
    if (el->type == iota::model::ElementType::Lyrics && keyStr == "lyricPreset") {
      iota::model::applyLyricPreset(el->props, valStr);
    }
    if (auto* updated = el->props.find(keyStr); updated && tag.rfind("_child", 0) == 0) {
      iota::model::seedVariantChildren(*updated, keyStr, valStr);
    }
    gState.projectDirty = true;
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetPropertyMVar(JNIEnv* env,
                                                            jobject /*thiz*/,
                                                            jint compIdx,
                                                            jint elemIdx,
                                                            jint effectIdx,
                                                            jstring key,
                                                            jfloat baseVal,
                                                            jstring measureWhat,
                                                            jfloat amount) {
  if (!key) return;
  const char* kChars = env->GetStringUTFChars(key, nullptr);
  std::string keyStr = kChars ? kChars : "";
  env->ReleaseStringUTFChars(key, kChars);

  std::string mw = "Constant";
  if (measureWhat) {
    const char* mChars = env->GetStringUTFChars(measureWhat, nullptr);
    if (mChars) mw = mChars;
    env->ReleaseStringUTFChars(measureWhat, mChars);
  }

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (auto* el = findTargetElementLocked(compIdx, elemIdx, effectIdx)) {
    std::string tag = "mvarf";
    std::string group = "0_general";
    if (auto* entry = el->props.find(keyStr)) {
      if (!entry->typeTag.empty()) tag = entry->typeTag;
      if (!entry->groupTag.empty()) group = entry->groupTag;
    }
    iota::model::MVariableFloat mv = iota::model::MVariableFloat::constant(baseVal);
    if (!mw.empty() && mw != "Nothing" && mw != "Constant") {
      mv.slots.push_back(iota::model::MeasuredVar{mw, amount, amount});
    }
    el->props.setMVar(keyStr, mv, tag, group);
    gState.projectDirty = true;
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativePushUndoSnapshot(JNIEnv* env,
                                                               jobject /*thiz*/,
                                                               jstring label) {
  std::string desc = "Edit";
  if (label) {
    const char* chars = env->GetStringUTFChars(label, nullptr);
    if (chars) desc = chars;
    env->ReleaseStringUTFChars(label, chars);
  }
  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.commandStack.pushSnapshot(std::move(desc), gState.project);
  gState.projectDirty = true;
}

JNIEXPORT jboolean JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeUndo(JNIEnv* /*env*/, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  if (const auto* snap = gState.commandStack.undo()) {
    gState.project = *snap;
    gState.pendingAssetInvalidate = true;
    gState.projectDirty = gState.commandStack.canUndo();
    return JNI_TRUE;
  }
  return JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeRedo(JNIEnv* /*env*/, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  if (const auto* snap = gState.commandStack.redo()) {
    gState.project = *snap;
    gState.pendingAssetInvalidate = true;
    gState.projectDirty = true;
    return JNI_TRUE;
  }
  return JNI_FALSE;
}

JNIEXPORT jbooleanArray JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeCanUndoRedo(JNIEnv* env, jobject /*thiz*/) {
  jboolean flags[3] = {JNI_FALSE, JNI_FALSE, JNI_FALSE};
  {
    std::lock_guard<std::mutex> lock(gState.mutex);
    flags[0] = gState.commandStack.canUndo() ? JNI_TRUE : JNI_FALSE;
    flags[1] = gState.commandStack.canRedo() ? JNI_TRUE : JNI_FALSE;
    flags[2] = gState.projectDirty ? JNI_TRUE : JNI_FALSE;
  }
  jbooleanArray arr = env->NewBooleanArray(3);
  if (arr) env->SetBooleanArrayRegion(arr, 0, 3, flags);
  return arr;
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeAddLayer(JNIEnv* env,
                                                     jobject /*thiz*/,
                                                     jint compIdx,
                                                     jstring typeName) {
  if (!typeName) return env->NewStringUTF("Missing layer type");
  const char* chars = env->GetStringUTFChars(typeName, nullptr);
  std::string tStr = chars ? chars : "";
  env->ReleaseStringUTFChars(typeName, chars);

  const auto elType = iota::model::elementTypeFromString(tStr);
  if (elType == iota::model::ElementType::Unknown) {
    return env->NewStringUTF("Unknown layer type");
  }

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (compIdx < 0 || compIdx >= static_cast<int>(gState.project.compositions.size())) {
    return env->NewStringUTF("Invalid composition");
  }
  auto el = iota::model::createDefaultElement(elType);
  gState.project.compositions[static_cast<size_t>(compIdx)].elements.push_back(std::move(el));
  gState.commandStack.pushSnapshot("Add " + tStr, gState.project);
  gState.projectDirty = true;
  return env->NewStringUTF("");
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeDeleteLayer(JNIEnv* /*env*/,
                                                        jobject /*thiz*/,
                                                        jint compIdx,
                                                        jint elemIdx,
                                                        jint effectIdx) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  if (compIdx < 0 || compIdx >= static_cast<int>(gState.project.compositions.size())) return;
  auto& comp = gState.project.compositions[static_cast<size_t>(compIdx)];
  if (elemIdx == -1) {
    if (effectIdx >= 0 && effectIdx < static_cast<int>(comp.effects.size())) {
      comp.effects.erase(comp.effects.begin() + effectIdx);
    }
  } else if (elemIdx >= 0 && elemIdx < static_cast<int>(comp.elements.size())) {
    if (effectIdx >= 0) {
      auto& fxs = comp.elements[static_cast<size_t>(elemIdx)].effects;
      if (effectIdx < static_cast<int>(fxs.size())) {
        fxs.erase(fxs.begin() + effectIdx);
      }
    } else {
      comp.elements.erase(comp.elements.begin() + elemIdx);
    }
  }
  gState.commandStack.pushSnapshot("Delete layer", gState.project);
  gState.projectDirty = true;
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeDuplicateLayer(JNIEnv* /*env*/,
                                                           jobject /*thiz*/,
                                                           jint compIdx,
                                                           jint elemIdx,
                                                           jint effectIdx) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  if (compIdx < 0 || compIdx >= static_cast<int>(gState.project.compositions.size())) return;
  auto& comp = gState.project.compositions[static_cast<size_t>(compIdx)];
  if (elemIdx >= 0 && elemIdx < static_cast<int>(comp.elements.size())) {
    if (effectIdx >= 0) {
      auto& fxs = comp.elements[static_cast<size_t>(elemIdx)].effects;
      if (effectIdx < static_cast<int>(fxs.size())) {
        auto copy = fxs[static_cast<size_t>(effectIdx)];
        copy.displayName += " Copy";
        fxs.insert(fxs.begin() + effectIdx + 1, std::move(copy));
      }
    } else {
      auto copy = comp.elements[static_cast<size_t>(elemIdx)];
      copy.displayName += " Copy";
      comp.elements.insert(comp.elements.begin() + elemIdx + 1, std::move(copy));
    }
    gState.commandStack.pushSnapshot("Duplicate layer", gState.project);
    gState.projectDirty = true;
  }
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeMoveLayer(JNIEnv* /*env*/,
                                                      jobject /*thiz*/,
                                                      jint compIdx,
                                                      jint elemIdx,
                                                      jint delta) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  if (compIdx < 0 || compIdx >= static_cast<int>(gState.project.compositions.size())) return;
  auto& elems = gState.project.compositions[static_cast<size_t>(compIdx)].elements;
  const int target = elemIdx + delta;
  if (elemIdx < 0 || elemIdx >= static_cast<int>(elems.size()) ||
      target < 0 || target >= static_cast<int>(elems.size())) {
    return;
  }
  std::swap(elems[static_cast<size_t>(elemIdx)], elems[static_cast<size_t>(target)]);
  gState.commandStack.pushSnapshot("Reorder layer", gState.project);
  gState.projectDirty = true;
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeAddInlineEffect(JNIEnv* env,
                                                            jobject /*thiz*/,
                                                            jint compIdx,
                                                            jint elemIdx,
                                                            jstring effectTypeName) {
  if (!effectTypeName) return env->NewStringUTF("Missing effect type");
  const char* chars = env->GetStringUTFChars(effectTypeName, nullptr);
  std::string tStr = chars ? chars : "";
  env->ReleaseStringUTFChars(effectTypeName, chars);

  const auto fxType = iota::model::elementTypeFromString(tStr);
  if (fxType == iota::model::ElementType::Unknown) {
    return env->NewStringUTF("Unknown effect type");
  }

  std::lock_guard<std::mutex> lock(gState.mutex);
  if (compIdx < 0 || compIdx >= static_cast<int>(gState.project.compositions.size())) {
    return env->NewStringUTF("Invalid composition");
  }
  auto& comp = gState.project.compositions[static_cast<size_t>(compIdx)];
  if (elemIdx < 0 || elemIdx >= static_cast<int>(comp.elements.size())) {
    return env->NewStringUTF("Invalid layer");
  }
  comp.elements[static_cast<size_t>(elemIdx)].effects.push_back(
      iota::model::createDefaultElement(fxType));
  gState.commandStack.pushSnapshot("Add " + tStr, gState.project);
  gState.projectDirty = true;
  return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeImportLocalAsset(JNIEnv* env,
                                                             jobject /*thiz*/,
                                                             jstring filename,
                                                             jbyteArray bytes) {
  if (!filename || !bytes) return env->NewStringUTF("");
  const char* fChars = env->GetStringUTFChars(filename, nullptr);
  std::string fStr = fChars ? fChars : "asset";
  env->ReleaseStringUTFChars(filename, fChars);

  const jsize len = env->GetArrayLength(bytes);
  std::vector<uint8_t> buf(static_cast<size_t>(len));
  env->GetByteArrayRegion(bytes, 0, len, reinterpret_cast<jbyte*>(buf.data()));

  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.project.localAssets[fStr] = iota::model::SharedBytes(std::move(buf));
  gState.pendingAssetInvalidate = true;
  gState.commandStack.pushSnapshot("Import " + fStr, gState.project);
  gState.projectDirty = true;
  const std::string uri = "local:" + fStr;
  return env->NewStringUTF(uri.c_str());
}

JNIEXPORT jint JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeAddComposition(JNIEnv* /*env*/, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  const int newIdx = static_cast<int>(gState.project.compositions.size());
  iota::model::Composition comp;
  comp.id = "comp_" + std::to_string(newIdx + 1);
  comp.displayName = "Composition " + std::to_string(newIdx + 1);
  gState.project.compositions.push_back(std::move(comp));
  gState.commandStack.pushSnapshot("Add Composition", gState.project);
  gState.projectDirty = true;
  return newIdx;
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeOrbitCamera(JNIEnv* /*env*/,
                                                        jobject /*thiz*/,
                                                        jfloat deltaYawDeg,
                                                        jfloat deltaPitchDeg) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  for (auto& comp : gState.project.compositions) {
    for (auto& el : comp.elements) {
      if (el.type == iota::model::ElementType::ParticleForm) {
        const float yaw = el.props.getFloat("cameraOrbitYaw", 0.0f) + deltaYawDeg;
        const float pitch = std::clamp(
            el.props.getFloat("cameraOrbitPitch", 18.0f) + deltaPitchDeg, -85.0f, 85.0f);
        el.props.setFloat("cameraOrbitYaw", std::fmod(yaw + 540.0f, 360.0f) - 180.0f, -180.0f, 180.0f, "4_camera");
        el.props.setFloat("cameraOrbitPitch", pitch, -85.0f, 85.0f, "4_camera");
      } else if (el.type == iota::model::ElementType::CustomShader) {
        if (el.props.contains("u_cameraTilt")) {
          const float tilt = std::clamp(
              el.props.getFloat("u_cameraTilt", 0.24f) + deltaPitchDeg * 0.008f, -1.2f, 1.2f);
          el.props.setFloat("u_cameraTilt", tilt, -1.2f, 1.2f, "2_shaderParams");
        }
        if (el.props.contains("u_cameraYaw")) {
          const float yaw = el.props.getFloat("u_cameraYaw", 0.0f) + deltaYawDeg * 0.015f;
          el.props.setFloat("u_cameraYaw", yaw, -3.14159f, 3.14159f, "2_shaderParams");
        }
      }
    }
  }
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSaveProjectToPath(JNIEnv* env,
                                                              jobject /*thiz*/,
                                                              jstring path) {
  if (!path) return env->NewStringUTF("Null output path");
  const char* chars = env->GetStringUTFChars(path, nullptr);
  std::string outPath = chars ? chars : "";
  env->ReleaseStringUTFChars(path, chars);

  std::lock_guard<std::mutex> lock(gState.mutex);
  std::string err;
  if (!iota::preset_io::saveProjectAsViz(gState.project, outPath, &err)) {
    const std::string msg = err.empty() ? "Failed to save .iota project" : err;
    appendErrorLogLocked("Save project: " + msg);
    return env->NewStringUTF(msg.c_str());
  }
  gState.projectDirty = false;
  return env->NewStringUTF("");
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeNewBlankProject(JNIEnv* /*env*/, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.project = iota::model::createStarterProject();
  syncAllCustomShadersLocked();
  gState.commandStack.clear(gState.project);
  gState.projectDirty = false;
  gState.pendingProjectReset = true;
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeLoadSyntheticAudio(JNIEnv* /*env*/, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  ensureAudioInitializedLocked();
  loadSyntheticPulseTrackLocked();
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeGetGpuInfo(JNIEnv* env, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  return env->NewStringUTF(gState.gpuSummary.c_str());
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeSetCacheDir(JNIEnv* env,
                                                        jobject /*thiz*/,
                                                        jstring path) {
  if (!path) return;
  const char* chars = env->GetStringUTFChars(path, nullptr);
  std::string dirStr = chars ? chars : "";
  env->ReleaseStringUTFChars(path, chars);
  std::lock_guard<std::mutex> lock(gState.mutex);
  gState.shaderCacheDir = std::move(dirStr);
  if (gState.device && !gState.shaderCacheDir.empty()) {
    gState.device->setShaderCacheDirectory(gState.shaderCacheDir);
  }
}

JNIEXPORT jstring JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeGetErrorLog(JNIEnv* env, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  std::string joined;
  for (size_t i = 0; i < gState.errorLog.size(); ++i) {
    if (i > 0) joined += "\n";
    joined += gState.errorLog[i];
  }
  return env->NewStringUTF(joined.c_str());
}

JNIEXPORT jboolean JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeRenderExportFrame(JNIEnv* /*env*/,
                                                               jobject /*thiz*/,
                                                               jdouble timeSec,
                                                               jfloat dtSec,
                                                               jint width,
                                                               jint height,
                                                               jboolean fxaa,
                                                               jboolean resetSim) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  if (!gState.glReady || !gState.renderer || !gState.device || !gState.audio || width <= 0 || height <= 0) {
    return JNI_FALSE;
  }

  if (gState.pendingProjectReset || resetSim == JNI_TRUE) {
    gState.renderer->invalidateLocalAssets();
    gState.renderer->resetSimulation();
    gState.pendingProjectReset = false;
    gState.pendingAssetInvalidate = false;
  } else if (gState.pendingAssetInvalidate) {
    gState.renderer->invalidateLocalAssets();
    gState.pendingAssetInvalidate = false;
  }

  iota::engine::FrameTiming timing;
  timing.dt = std::max(1.0f / 240.0f, static_cast<float>(dtSec));
  timing.totalTimeSec = static_cast<double>(timeSec);
  timing.playAccumTimeSec = static_cast<double>(timeSec);
  timing.isExporting = true;
  timing.fxaaEnabled = (fxaa == JNI_TRUE);
  timing.precompResolutionScale = 1.0f;
  timing.cubemapUpdateInterval = 1;
  timing.cubemapMaxFaceSize = 0;
  timing.forceSdrTargets = gState.forceSdrTargets;

  iota::engine::RenderFrameStats stats;
  gState.device->beginFrame();
  const auto finalRt = gState.renderer->renderFrame(
      gState.project, *gState.audio, timing, width, height, {}, &stats);
  if (!stats.lastError.empty() && stats.lastError != gState.lastLoggedError) {
    gState.lastLoggedError = stats.lastError;
    appendErrorLogLocked(stats.lastError);
    IOTA_LOGE("Export SceneRenderer error: %s", stats.lastError.c_str());
  }

  gState.device->bindRenderTarget({}, width, height);
  gState.device->setScissor(false);
  gState.device->setBlendMode(iota::core::BlendMode::Opaque);
  gState.device->clear(0.0f, 0.0f, 0.0f, 1.0f);

  const auto colorTex = gState.device->renderTargetColorTexture(finalRt);
  if (static_cast<bool>(colorTex) && static_cast<bool>(gState.presentShader)) {
    gState.device->useShader(gState.presentShader);
    gState.device->setUniformVec2(gState.presentShader, "u_scale", 1.0f, 1.0f);
    gState.device->setUniformInt(gState.presentShader, "u_tex", 0);
    gState.device->bindTexture(0, colorTex);
    gState.device->drawFullscreenQuad();
  }
  gState.device->endFrame();
  return JNI_TRUE;
}

JNIEXPORT jdoubleArray JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeGetAudioExportInfo(JNIEnv* env, jobject /*thiz*/) {
  double info[3] = {0.0, 44100.0, 0.0};
  {
    std::lock_guard<std::mutex> lock(gState.mutex);
    if (gState.audio && gState.audio->hasTrack()) {
      info[0] = 1.0;
      info[1] = static_cast<double>(std::max(8000, gState.audio->sampleRate()));
      info[2] = std::max(0.0, gState.audio->durationSeconds());
    }
  }
  jdoubleArray out = env->NewDoubleArray(3);
  if (out) {
    env->SetDoubleArrayRegion(out, 0, 3, info);
  }
  return out;
}

JNIEXPORT jshortArray JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeExtractAudioPcm16(JNIEnv* env,
                                                               jobject /*thiz*/,
                                                               jlong startFrame,
                                                               jint numFrames) {
  const int safeFrames = std::clamp(static_cast<int>(numFrames), 0, 65536);
  std::vector<int16_t> pcm;
  {
    std::lock_guard<std::mutex> lock(gState.mutex);
    if (gState.audio && safeFrames > 0) {
      gState.audio->extractStereoPcm16(static_cast<int64_t>(startFrame), safeFrames, pcm);
    } else {
      pcm.assign(static_cast<size_t>(safeFrames) * 2u, 0);
    }
  }
  const jsize len = static_cast<jsize>(pcm.size());
  jshortArray out = env->NewShortArray(len);
  if (out && len > 0) {
    env->SetShortArrayRegion(out, 0, len, reinterpret_cast<const jshort*>(pcm.data()));
  }
  return out;
}

JNIEXPORT void JNICALL
Java_dev_vorlie_iotastudio_IotaNative_nativeShutdown(JNIEnv* /*env*/, jobject /*thiz*/) {
  std::lock_guard<std::mutex> lock(gState.mutex);
  shutdownGlLocked();
  if (gState.audio) {
    gState.audio->pause();
  }
}

}  // extern "C"
