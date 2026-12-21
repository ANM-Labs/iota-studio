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

#include <doctest/doctest.h>

#include "iota/core/types.hpp"
#include "iota/engine/builtin_shader_library.hpp"
#include "iota/engine/shader_params.hpp"
#include "iota/export/video_exporter.hpp"
#include "iota/model/keyframes.hpp"
#include "iota/model/scene.hpp"
#include "iota/preset_io/preset_io.hpp"

#include <cmath>
#include <filesystem>

namespace {

float quatNorm(iota::core::Quat q) noexcept {
  return std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
}

constexpr float kPi = 3.14159265358979323846f;

}  // namespace

TEST_CASE("Quat normalization, Euler YPR round-trip, and shortest-path SLERP edge cases") {
  using iota::core::Quat;
  using iota::core::Vec3;

  // Degenerate zero quaternion normalizes to identity
  const Quat zNorm = Quat{0.0f, 0.0f, 0.0f, 0.0f}.normalized();
  CHECK(zNorm.x == doctest::Approx(0.0f));
  CHECK(zNorm.y == doctest::Approx(0.0f));
  CHECK(zNorm.z == doctest::Approx(0.0f));
  CHECK(zNorm.w == doctest::Approx(1.0f));

  // Basis rotation sanity checks: +yaw turns forward (-Z) right toward +X; +pitch tilts up toward +Y
  const Quat yaw90 = Quat::fromEulerYprDeg(90.0f, 0.0f, 0.0f);
  const Vec3 fwdYaw90 = yaw90.rotateVec({0.0f, 0.0f, -1.0f});
  CHECK(fwdYaw90.x == doctest::Approx(1.0f).epsilon(1e-4));
  CHECK(fwdYaw90.y == doctest::Approx(0.0f).epsilon(1e-4));
  CHECK(fwdYaw90.z == doctest::Approx(0.0f).epsilon(1e-4));

  const Quat pitchUp = Quat::fromEulerYprDeg(0.0f, 30.0f, 0.0f);
  const Vec3 fwdPitch = pitchUp.rotateVec({0.0f, 0.0f, -1.0f});
  CHECK(fwdPitch.y == doctest::Approx(0.5f).epsilon(1e-4));
  CHECK(fwdPitch.z == doctest::Approx(-std::sqrt(3.0f) * 0.5f).epsilon(1e-4));

  // Euler YPR round-trip across quadrants
  const Vec3 samples[] = {
      {0.0f, 0.0f, 0.0f},
      {45.0f, 12.0f, -3.5f},
      {-120.0f, -18.0f, 8.0f},
      {165.0f, 5.0f, 0.0f},
      {-35.0f, 75.0f, 15.0f},
  };
  for (const auto& ypr : samples) {
    const Quat q = Quat::fromEulerYprDeg(ypr.x, ypr.y, ypr.z);
    CHECK(quatNorm(q) == doctest::Approx(1.0f).epsilon(1e-5));
    const Vec3 rt = q.toEulerYprDeg();
    CHECK(rt.x == doctest::Approx(ypr.x).epsilon(1e-3));
    CHECK(rt.y == doctest::Approx(ypr.y).epsilon(1e-3));
    CHECK(rt.z == doctest::Approx(ypr.z).epsilon(1e-3));
  }

  // Gimbal pole check: no NaN/Inf
  const Quat pole = Quat::fromEulerYprDeg(40.0f, 90.0f, 10.0f);
  const Vec3 poleYpr = pole.toEulerYprDeg();
  CHECK(std::isfinite(poleYpr.x));
  CHECK(std::isfinite(poleYpr.y));
  CHECK(std::isfinite(poleYpr.z));
  CHECK(poleYpr.y == doctest::Approx(90.0f).epsilon(1e-3));

  // Antipodal / double-cover: q and -q represent identical orientation -> slerp stays put
  const Quat a = Quat::fromEulerYprDeg(32.0f, -7.0f, 2.0f);
  const Quat negA{-a.x, -a.y, -a.z, -a.w};
  CHECK(Quat::angleRad(a, negA) == doctest::Approx(0.0f).epsilon(1e-5));
  const Quat midAntipodal = Quat::slerp(a, negA, 0.5f);
  CHECK(quatNorm(midAntipodal) == doctest::Approx(1.0f).epsilon(1e-5));
  CHECK(Quat::angleRad(a, midAntipodal) == doctest::Approx(0.0f).epsilon(1e-5));

  // Nearly identical quaternions (angle = 1e-6 rad)
  const Quat nearB = Quat::fromEulerYprDeg(32.0f + 0.000057f, -7.0f, 2.0f);
  const Quat midNear = Quat::slerp(a, nearB, 0.5f);
  CHECK(std::isfinite(midNear.x));
  CHECK(std::isfinite(midNear.w));
  CHECK(quatNorm(midNear) == doctest::Approx(1.0f).epsilon(1e-5));

  // 180-degree opposite orientations stay unit length and pass halfway at 90 deg
  const Quat q0 = Quat::fromEulerYprDeg(0.0f, 0.0f, 0.0f);
  const Quat q180 = Quat::fromEulerYprDeg(180.0f, 0.0f, 0.0f);
  CHECK(Quat::angleRad(q0, q180) == doctest::Approx(kPi).epsilon(1e-4));
  const Quat qMid = Quat::slerp(q0, q180, 0.5f);
  CHECK(quatNorm(qMid) == doctest::Approx(1.0f).epsilon(1e-5));
  CHECK(Quat::angleRad(q0, qMid) == doctest::Approx(kPi * 0.5f).epsilon(1e-4));
  CHECK(Quat::angleRad(qMid, q180) == doctest::Approx(kPi * 0.5f).epsilon(1e-4));

  // Constant angular speed under linear t
  const Quat qA = Quat::fromEulerYprDeg(0.0f, 0.0f, 0.0f);
  const Quat qB = Quat::fromEulerYprDeg(80.0f, 15.0f, 5.0f);
  const Quat s0 = Quat::slerp(qA, qB, 0.0f);
  const Quat s1 = Quat::slerp(qA, qB, 0.25f);
  const Quat s2 = Quat::slerp(qA, qB, 0.50f);
  const Quat s3 = Quat::slerp(qA, qB, 0.75f);
  const float d01 = Quat::angleRad(s0, s1);
  const float d12 = Quat::angleRad(s1, s2);
  const float d23 = Quat::angleRad(s2, s3);
  CHECK(d01 == doctest::Approx(d12).epsilon(1e-4));
  CHECK(d12 == doctest::Approx(d23).epsilon(1e-4));
}

TEST_CASE("Quat seamless 24s 360-degree keyframe loop has matched orientation and angular velocity") {
  using namespace iota::model;
  using iota::core::Quat;

  KeyframeTrack tr;
  tr.compositionIndex = 0;
  tr.elementIndex = 0;
  tr.propertyPath = "u_camRot";
  tr.valueType = KeyframeValueType::Quat;

  constexpr int kSegs = 8;
  constexpr double kLoopSec = 24.0;
  for (int i = 0; i <= kSegs; ++i) {
    const double t = kLoopSec * (static_cast<double>(i) / static_cast<double>(kSegs));
    const float yawDeg = static_cast<float>(i) * (360.0f / static_cast<float>(kSegs));
    Keyframe kf;
    kf.timeSec = t;
    kf.value = Quat::fromEulerYprDeg(yawDeg, 0.0f, 0.0f);
    kf.easing = KeyframeEasing::Linear;
    tr.keyframes.push_back(kf);
  }

  const Quat qStart = std::get<Quat>(evaluateKeyframeTrack(tr, 0.0));
  const Quat qEnd = std::get<Quat>(evaluateKeyframeTrack(tr, kLoopSec));
  CHECK(Quat::angleRad(qStart, qEnd) == doctest::Approx(0.0f).epsilon(1e-4));

  constexpr double dt = 1.0 / 60.0;
  const Quat qAfter = std::get<Quat>(evaluateKeyframeTrack(tr, dt));
  const Quat qBefore = std::get<Quat>(evaluateKeyframeTrack(tr, kLoopSec - dt));
  const float omegaStart = Quat::angleRad(qStart, qAfter) / static_cast<float>(dt);
  const float omegaEnd = Quat::angleRad(qBefore, qEnd) / static_cast<float>(dt);
  const float expectedOmega = (2.0f * kPi) / static_cast<float>(kLoopSec);
  CHECK(omegaStart == doctest::Approx(expectedOmega).epsilon(1e-3));
  CHECK(omegaEnd == doctest::Approx(expectedOmega).epsilon(1e-3));

  // Verify forward vector sweeps smoothly around +X (right) at t=6s and -Z (back) at t=12s
  const Quat q6 = std::get<Quat>(evaluateKeyframeTrack(tr, 6.0));
  const Quat q12 = std::get<Quat>(evaluateKeyframeTrack(tr, 12.0));
  const auto f6 = q6.rotateVec({0.0f, 0.0f, -1.0f});
  const auto f12 = q12.rotateVec({0.0f, 0.0f, -1.0f});
  CHECK(f6.x == doctest::Approx(1.0f).epsilon(1e-3));
  CHECK(f12.z == doctest::Approx(1.0f).epsilon(1e-3));
}

TEST_CASE("Shader @param vec3/quat, cubemap_camera preset, and .iota round-trip") {
  using namespace iota::model;
  using iota::core::Quat;
  using iota::core::Vec3;

  const auto* preset = iota::engine::findBuiltinShaderPreset("cubemap_camera");
  REQUIRE(preset != nullptr);

  const auto specs = iota::engine::parseShaderParamAnnotations(preset->fragmentSource);
  bool foundRot = false, foundPos = false, foundFov = false;
  for (const auto& sp : specs) {
    if (sp.name == "u_camRot" && sp.type == iota::engine::ShaderParamType::Quat) foundRot = true;
    if (sp.name == "u_camPos" && sp.type == iota::engine::ShaderParamType::Vec3) foundPos = true;
    if (sp.name == "u_camFov" && sp.type == iota::engine::ShaderParamType::Float) foundFov = true;
  }
  CHECK(foundRot);
  CHECK(foundPos);
  CHECK(foundFov);

  Project proj = createStarterProject();
  proj.compositions.clear();
  Composition comp0 = createDefaultComposition(0);
  comp0.id = "comp_0";
  Element cam = createDefaultElement(ElementType::CustomShader);
  cam.displayName = "Camera";
  const std::string asset = iota::engine::instantiateBuiltinShaderAsset(proj, *preset);
  cam.props.setString("shaderFragment", "local:" + asset, "etxt", "shader");
  iota::engine::syncShaderParamsToElementProps(cam, specs);
  cam.props.setVec3("u_camPos", {1.5f, 0.25f, -2.0f}, -50.0f, 50.0f, "2_shaderParams");
  const Quat qInit = Quat::fromEulerYprDeg(45.0f, -5.0f, 1.5f);
  cam.props.setQuat("u_camRot", qInit, "2_shaderParams");
  comp0.elements.push_back(std::move(cam));
  proj.compositions.push_back(std::move(comp0));

  upsertKeyframe(proj.desktopTracks, 0, 0, "u_camRot", KeyframeValueType::Quat,
                 Keyframe{0.0, Quat::fromEulerYprDeg(0.0f, 0.0f, 0.0f)});
  upsertKeyframe(proj.desktopTracks, 0, 0, "u_camRot", KeyframeValueType::Quat,
                 Keyframe{4.0, Quat::fromEulerYprDeg(90.0f, 10.0f, 0.0f)});
  upsertKeyframe(proj.desktopTracks, 0, 0, "u_camPos", KeyframeValueType::Vec3,
                 Keyframe{0.0, Vec3{0.0f, 0.0f, 0.0f}});
  upsertKeyframe(proj.desktopTracks, 0, 0, "u_camPos", KeyframeValueType::Vec3,
                 Keyframe{4.0, Vec3{2.0f, -1.0f, 3.0f}});

  const auto tmpPath = std::filesystem::temp_directory_path() / "iota_quat_camera_roundtrip_test.iota";
  std::string err;
  REQUIRE(iota::preset_io::saveProjectAsViz(proj, tmpPath, &err));

  auto loaded = iota::preset_io::loadProjectFromFile(tmpPath, &err);
  std::error_code ec;
  std::filesystem::remove(tmpPath, ec);
  REQUIRE(loaded.has_value());

  const auto& loadedCam = loaded->compositions[0].elements[0];
  const Vec3 loadedPos = loadedCam.props.getVec3("u_camPos");
  CHECK(loadedPos.x == doctest::Approx(1.5f).epsilon(1e-4));
  CHECK(loadedPos.y == doctest::Approx(0.25f).epsilon(1e-4));
  CHECK(loadedPos.z == doctest::Approx(-2.0f).epsilon(1e-4));
  CHECK(Quat::angleRad(loadedCam.props.getQuat("u_camRot"), qInit) == doctest::Approx(0.0f).epsilon(1e-4));

  const auto* rotTrack = findKeyframeTrack(loaded->desktopTracks, 0, 0, "u_camRot");
  REQUIRE(rotTrack != nullptr);
  CHECK(rotTrack->valueType == KeyframeValueType::Quat);
  const Quat qMidLoaded = std::get<Quat>(evaluateKeyframeTrack(*rotTrack, 2.0));
  const Quat qMidExpected = Quat::slerp(
      Quat::fromEulerYprDeg(0.0f, 0.0f, 0.0f),
      Quat::fromEulerYprDeg(90.0f, 10.0f, 0.0f),
      0.5f);
  CHECK(Quat::angleRad(qMidLoaded, qMidExpected) == doctest::Approx(0.0f).epsilon(1e-4));

  const auto* posTrack = findKeyframeTrack(loaded->desktopTracks, 0, 0, "u_camPos");
  REQUIRE(posTrack != nullptr);
  CHECK(posTrack->valueType == KeyframeValueType::Vec3);
  const Vec3 posMid = std::get<Vec3>(evaluateKeyframeTrack(*posTrack, 2.0));
  CHECK(posMid.x == doctest::Approx(1.0f).epsilon(1e-4));
  CHECK(posMid.y == doctest::Approx(-0.5f).epsilon(1e-4));
  CHECK(posMid.z == doctest::Approx(1.5f).epsilon(1e-4));
}

TEST_CASE("ExportSettings defaults align16=false for exact 1920x1080 while keeping alignment configurable") {
  iota::export_video::ExportSettings cfg;
  CHECK_FALSE(cfg.align16);
}
