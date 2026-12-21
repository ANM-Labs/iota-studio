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

#include "iota/core/types.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace iota::core {

BlendMode blendModeFromString(std::string_view name, BlendMode fallback) noexcept {
  if (name == "Alpha" || name == "0") return BlendMode::Alpha;
  if (name == "Screen" || name == "1") return BlendMode::Screen;
  if (name == "Add" || name == "2") return BlendMode::Add;
  if (name == "3" || name == "Opaque") return BlendMode::Opaque;
  if (name == "PreMulAlpha" || name == "4") return BlendMode::PreMulAlpha;
  if (name == "AddAlpha" || name == "5") return BlendMode::AddAlpha;
  if (name == "6" || name == "Inverse") return BlendMode::Inverse;
  if (name == "Multiply") return BlendMode::Multiply;
  if (name == "Overlay") return BlendMode::Overlay;
  if (name == "SoftLight") return BlendMode::SoftLight;
  if (name == "HardLight") return BlendMode::HardLight;
  if (name == "ColorDodge") return BlendMode::ColorDodge;
  if (name == "Difference") return BlendMode::Difference;
  if (name == "Exclusion") return BlendMode::Exclusion;
  if (name == "Subtract") return BlendMode::Subtract;
  if (name == "Lighten") return BlendMode::Lighten;
  if (name == "Darken") return BlendMode::Darken;
  return fallback;
}

std::string_view blendModeToString(BlendMode mode) noexcept {
  switch (mode) {
    case BlendMode::Alpha: return "Alpha";
    case BlendMode::Screen: return "Screen";
    case BlendMode::Add: return "Add";
    case BlendMode::Opaque: return "3";
    case BlendMode::PreMulAlpha: return "PreMulAlpha";
    case BlendMode::AddAlpha: return "AddAlpha";
    case BlendMode::Inverse: return "6";
    case BlendMode::Multiply: return "Multiply";
    case BlendMode::Overlay: return "Overlay";
    case BlendMode::SoftLight: return "SoftLight";
    case BlendMode::HardLight: return "HardLight";
    case BlendMode::ColorDodge: return "ColorDodge";
    case BlendMode::Difference: return "Difference";
    case BlendMode::Exclusion: return "Exclusion";
    case BlendMode::Subtract: return "Subtract";
    case BlendMode::Lighten: return "Lighten";
    case BlendMode::Darken: return "Darken";
  }
  return "Alpha";
}

void ColorRgba::toFloat4(float out[4]) const noexcept {
  constexpr float kInv255 = 1.0f / 255.0f;
  out[0] = static_cast<float>(r) * kInv255;
  out[1] = static_cast<float>(g) * kInv255;
  out[2] = static_cast<float>(b) * kInv255;
  out[3] = static_cast<float>(a) * kInv255;
}

ColorRgba ColorRgba::fromFloat4(const float rgba[4]) noexcept {
  auto toByte = [](float v) noexcept -> uint8_t {
    const float clamped = std::clamp(v, 0.0f, 1.0f);
    return static_cast<uint8_t>(clamped * 255.0f + 0.5f);
  };
  return {toByte(rgba[0]), toByte(rgba[1]), toByte(rgba[2]), toByte(rgba[3])};
}

namespace {

float hue2rgb(float p, float q, float t) noexcept {
  if (t < 0.0f) t += 1.0f;
  if (t > 1.0f) t -= 1.0f;
  if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
  if (t < 0.5f) return q;
  if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
  return p;
}

std::optional<float> parseFloat(std::string_view sv) noexcept {
  sv = trim(sv);
  if (sv.empty()) return std::nullopt;
#if defined(__ANDROID__)
  if (sv.size() >= 64) return std::nullopt;
  char buf[64];
  std::memcpy(buf, sv.data(), sv.size());
  buf[sv.size()] = '\0';
  char* end = nullptr;
  const float val = std::strtof(buf, &end);
  if (end != buf + sv.size() || !std::isfinite(val)) return std::nullopt;
  return val;
#else
  float val = 0.0f;
  auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
  if (ec != std::errc() || ptr != sv.data() + sv.size()) return std::nullopt;
  return val;
#endif
}

} // namespace

ColorRgba ColorHslaNorm::toRgba() const noexcept {
  float hue = h - std::floor(h);
  if (hue < 0.0f) hue += 1.0f;
  const float sat = std::clamp(s, 0.0f, 1.0f);
  const float lum = std::clamp(l, 0.0f, 1.0f);
  const float alp = std::clamp(a, 0.0f, 1.0f);

  float r = lum, g = lum, b = lum;
  if (sat > 1e-6f) {
    const float q = lum < 0.5f ? lum * (1.0f + sat) : lum + sat - lum * sat;
    const float p = 2.0f * lum - q;
    r = hue2rgb(p, q, hue + 1.0f / 3.0f);
    g = hue2rgb(p, q, hue);
    b = hue2rgb(p, q, hue - 1.0f / 3.0f);
  }
  const float rgba[4] = {r, g, b, alp};
  return ColorRgba::fromFloat4(rgba);
}

ColorHslaNorm ColorHslaNorm::fromRgba(ColorRgba c) noexcept {
  float f[4];
  c.toFloat4(f);
  const float maxC = std::max({f[0], f[1], f[2]});
  const float minC = std::min({f[0], f[1], f[2]});
  const float lum = 0.5f * (maxC + minC);
  float hue = 0.0f;
  float sat = 0.0f;
  const float d = maxC - minC;
  if (d > 1e-6f) {
    sat = lum > 0.5f ? d / (2.0f - maxC - minC) : d / (maxC + minC);
    if (maxC == f[0]) {
      hue = (f[1] - f[2]) / d + (f[1] < f[2] ? 6.0f : 0.0f);
    } else if (maxC == f[1]) {
      hue = (f[2] - f[0]) / d + 2.0f;
    } else {
      hue = (f[0] - f[1]) / d + 4.0f;
    }
    hue /= 6.0f;
  }
  return {hue, sat, lum, f[3]};
}

ColorHslaNorm ColorHslaNorm::lerp(ColorHslaNorm c0, ColorHslaNorm c1, float t) noexcept {
  const float u = std::clamp(t, 0.0f, 1.0f);
  const float inv = 1.0f - u;
  return {
      inv * c0.h + u * c1.h,
      inv * c0.s + u * c1.s,
      inv * c0.l + u * c1.l,
      inv * c0.a + u * c1.a,
  };
}

namespace {

constexpr float kPiF = 3.14159265358979323846f;
constexpr float kDegToRadF = kPiF / 180.0f;
constexpr float kRadToDegF = 180.0f / kPiF;

Quat quatMul(Quat a, Quat b) noexcept {
  return {
      a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
      a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
      a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
      a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
  };
}

Quat quatAxisAngle(Vec3 axis, float rad) noexcept {
  const float half = 0.5f * rad;
  const float s = std::sin(half);
  return {axis.x * s, axis.y * s, axis.z * s, std::cos(half)};
}

}  // namespace

Quat Quat::normalized() const noexcept {
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(w)) {
    return identity();
  }
  const float normSq = x * x + y * y + z * z + w * w;
  if (!(normSq > 1e-12f) || !std::isfinite(normSq)) {
    return identity();
  }
  const float inv = 1.0f / std::sqrt(normSq);
  return {x * inv, y * inv, z * inv, w * inv};
}

float Quat::angleRad(Quat a, Quat b) noexcept {
  const Quat na = a.normalized();
  const Quat nb = b.normalized();
  const double d = static_cast<double>(na.x) * nb.x +
                   static_cast<double>(na.y) * nb.y +
                   static_cast<double>(na.z) * nb.z +
                   static_cast<double>(na.w) * nb.w;
  const double qx = static_cast<double>(na.w) * nb.x - static_cast<double>(na.x) * nb.w -
                    static_cast<double>(na.y) * nb.z + static_cast<double>(na.z) * nb.y;
  const double qy = static_cast<double>(na.w) * nb.y + static_cast<double>(na.x) * nb.z -
                    static_cast<double>(na.y) * nb.w - static_cast<double>(na.z) * nb.x;
  const double qz = static_cast<double>(na.w) * nb.z - static_cast<double>(na.x) * nb.y +
                    static_cast<double>(na.y) * nb.x - static_cast<double>(na.z) * nb.w;
  const double sinHalf = std::sqrt(qx * qx + qy * qy + qz * qz);
  const double cosHalf = std::abs(d);
  return static_cast<float>(2.0 * std::atan2(sinHalf, cosHalf));
}

Quat Quat::slerp(Quat a, Quat b, float t) noexcept {
  const Quat na = a.normalized();
  Quat nb = b.normalized();
  float d = dot(na, nb);
  if (d < 0.0f) {
    nb = {-nb.x, -nb.y, -nb.z, -nb.w};
    d = -d;
  }
  const float u = std::clamp(t, 0.0f, 1.0f);
  if (d > 0.99995f) {
    const float inv = 1.0f - u;
    return Quat{
        inv * na.x + u * nb.x,
        inv * na.y + u * nb.y,
        inv * na.z + u * nb.z,
        inv * na.w + u * nb.w,
    }.normalized();
  }
  const float theta = std::acos(std::clamp(d, -1.0f, 1.0f));
  const float sinTheta = std::sin(theta);
  if (std::abs(sinTheta) <= 1e-6f) {
    const float inv = 1.0f - u;
    return Quat{
        inv * na.x + u * nb.x,
        inv * na.y + u * nb.y,
        inv * na.z + u * nb.z,
        inv * na.w + u * nb.w,
    }.normalized();
  }
  const float w0 = std::sin((1.0f - u) * theta) / sinTheta;
  const float w1 = std::sin(u * theta) / sinTheta;
  return Quat{
      w0 * na.x + w1 * nb.x,
      w0 * na.y + w1 * nb.y,
      w0 * na.z + w1 * nb.z,
      w0 * na.w + w1 * nb.w,
  }.normalized();
}

Quat Quat::fromEulerYprDeg(float yawDeg, float pitchDeg, float rollDeg) noexcept {
  const float yawRad = yawDeg * kDegToRadF;
  const float pitchRad = pitchDeg * kDegToRadF;
  const float rollRad = rollDeg * kDegToRadF;
  const Quat qYaw = quatAxisAngle({0.0f, 1.0f, 0.0f}, -yawRad);
  const Quat qPitch = quatAxisAngle({1.0f, 0.0f, 0.0f}, pitchRad);
  const Quat qRoll = quatAxisAngle({0.0f, 0.0f, 1.0f}, -rollRad);
  return quatMul(quatMul(qYaw, qPitch), qRoll).normalized();
}

Vec3 Quat::rotateVec(Vec3 v) const noexcept {
  const Quat q = normalized();
  const Vec3 qv{q.x, q.y, q.z};
  auto cross = [](Vec3 a, Vec3 b) noexcept -> Vec3 {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
  };
  const Vec3 t = cross(qv, v) + v * q.w;
  return v + cross(qv, t) * 2.0f;
}

Vec3 Quat::toEulerYprDeg() const noexcept {
  const Quat q = normalized();
  const Vec3 right = q.rotateVec({1.0f, 0.0f, 0.0f});
  const Vec3 up = q.rotateVec({0.0f, 1.0f, 0.0f});
  const Vec3 forward = q.rotateVec({0.0f, 0.0f, -1.0f});
  const float pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
  float yaw = 0.0f;
  float roll = 0.0f;
  if (std::abs(forward.y) < 0.99999f) {
    yaw = std::atan2(forward.x, -forward.z);
    roll = std::atan2(-right.y, up.y);
  } else {
    roll = 0.0f;
    yaw = std::atan2(-right.z, right.x);
  }
  return {yaw * kRadToDegF, pitch * kRadToDegF, roll * kRadToDegF};
}

std::string_view trim(std::string_view sv) noexcept {
  while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
    sv.remove_prefix(1);
  }
  while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
    sv.remove_suffix(1);
  }
  return sv;
}

std::vector<std::string_view> splitWhitespace(std::string_view sv) {
  std::vector<std::string_view> out;
  size_t i = 0;
  while (i < sv.size()) {
    while (i < sv.size() && (sv[i] == ' ' || sv[i] == '\t' || sv[i] == '\r' || sv[i] == '\n')) ++i;
    if (i >= sv.size()) break;
    size_t start = i;
    while (i < sv.size() && sv[i] != ' ' && sv[i] != '\t' && sv[i] != '\r' && sv[i] != '\n') ++i;
    out.push_back(sv.substr(start, i - start));
  }
  return out;
}

std::vector<std::string_view> splitChar(std::string_view sv, char sep) {
  std::vector<std::string_view> out;
  size_t start = 0;
  while (start <= sv.size()) {
    const size_t pos = sv.find(sep, start);
    if (pos == std::string_view::npos) {
      out.push_back(sv.substr(start));
      break;
    }
    out.push_back(sv.substr(start, pos - start));
    start = pos + 1;
  }
  return out;
}

std::string_view nextWhitespaceToken(std::string_view& sv) noexcept {
  size_t i = 0;
  const size_t n = sv.size();
  while (i < n && (sv[i] == ' ' || sv[i] == '\t' || sv[i] == '\r' || sv[i] == '\n')) {
    ++i;
  }
  const size_t start = i;
  while (i < n && sv[i] != ' ' && sv[i] != '\t' && sv[i] != '\r' && sv[i] != '\n') {
    ++i;
  }
  sv.remove_prefix(i);
  return std::string_view(sv.data() - (i - start), i - start);
}

std::optional<Vec2> parseF2(std::string_view sv) noexcept {
  const std::string_view t0 = nextWhitespaceToken(sv);
  const std::string_view t1 = nextWhitespaceToken(sv);
  if (t0.empty() || t1.empty()) return std::nullopt;
  auto x = parseFloat(t0);
  auto y = parseFloat(t1);
  if (!x || !y) return std::nullopt;
  return Vec2{*x, *y};
}

namespace {

void appendFixed6(std::string& out, float value) {
  char buf[64]{};
  if (std::isfinite(value)) {
    const auto [ptr, ec] =
        std::to_chars(buf, buf + sizeof(buf), static_cast<double>(value), std::chars_format::fixed, 6);
    if (ec == std::errc{}) {
      out.append(buf, ptr);
      return;
    }
  }
  out += "0.000000";
}

}  // namespace

std::string formatF2(Vec2 v) {
  std::string out;
  out.reserve(32);
  appendFixed6(out, v.x);
  out.push_back(' ');
  appendFixed6(out, v.y);
  return out;
}

std::optional<Vec3> parseF3(std::string_view sv) noexcept {
  const std::string_view t0 = nextWhitespaceToken(sv);
  const std::string_view t1 = nextWhitespaceToken(sv);
  const std::string_view t2 = nextWhitespaceToken(sv);
  if (t0.empty() || t1.empty() || t2.empty()) return std::nullopt;
  auto x = parseFloat(t0);
  auto y = parseFloat(t1);
  auto z = parseFloat(t2);
  if (!x || !y || !z) return std::nullopt;
  return Vec3{*x, *y, *z};
}

std::string formatF3(Vec3 v) {
  std::string out;
  out.reserve(48);
  appendFixed6(out, v.x);
  out.push_back(' ');
  appendFixed6(out, v.y);
  out.push_back(' ');
  appendFixed6(out, v.z);
  return out;
}

std::optional<Quat> parseQuat(std::string_view sv) noexcept {
  const std::string_view t0 = nextWhitespaceToken(sv);
  const std::string_view t1 = nextWhitespaceToken(sv);
  const std::string_view t2 = nextWhitespaceToken(sv);
  const std::string_view t3 = nextWhitespaceToken(sv);
  if (t0.empty() || t1.empty() || t2.empty() || t3.empty()) return std::nullopt;
  auto x = parseFloat(t0);
  auto y = parseFloat(t1);
  auto z = parseFloat(t2);
  auto w = parseFloat(t3);
  if (!x || !y || !z || !w) return std::nullopt;
  return Quat{*x, *y, *z, *w}.normalized();
}

std::string formatQuat(Quat q) {
  const Quat nq = q.normalized();
  std::string out;
  out.reserve(64);
  appendFixed6(out, nq.x);
  out.push_back(' ');
  appendFixed6(out, nq.y);
  out.push_back(' ');
  appendFixed6(out, nq.z);
  out.push_back(' ');
  appendFixed6(out, nq.w);
  return out;
}

std::optional<ColorHslaNorm> parseHsla4f(std::string_view sv) noexcept {
  const std::string_view t0 = nextWhitespaceToken(sv);
  const std::string_view t1 = nextWhitespaceToken(sv);
  const std::string_view t2 = nextWhitespaceToken(sv);
  const std::string_view t3 = nextWhitespaceToken(sv);
  if (t0.empty() || t1.empty() || t2.empty() || t3.empty()) return std::nullopt;
  auto h = parseFloat(t0);
  auto s = parseFloat(t1);
  auto l = parseFloat(t2);
  auto a = parseFloat(t3);
  if (!h || !s || !l || !a) return std::nullopt;
  return ColorHslaNorm{*h, *s, *l, *a};
}

std::string formatHsla4f(ColorHslaNorm c) {
  std::string out;
  out.reserve(64);
  appendFixed6(out, c.h);
  out.push_back(' ');
  appendFixed6(out, c.s);
  out.push_back(' ');
  appendFixed6(out, c.l);
  out.push_back(' ');
  appendFixed6(out, c.a);
  return out;
}

} // namespace iota::core
