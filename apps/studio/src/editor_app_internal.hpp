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

#include "iota/core/utf8_path.hpp"
#include "iota/model/scene.hpp"

#include <GLFW/glfw3.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <variant>
#include <vector>

namespace iota::studio {

#ifdef IOTA_ENABLE_MCP
inline constexpr bool kPreferMcpReleaseAsset = true;
#else
inline constexpr bool kPreferMcpReleaseAsset = false;
#endif

inline void convertExternalVideoPathsToPortable(iota::model::Project& proj,
                                                const std::filesystem::path& projectPath) {
  for (auto& comp : proj.compositions) {
    for (auto& el : comp.elements) {
      if (el.type != iota::model::ElementType::Video) continue;
      if (auto* ep = el.props.find("videoPath")) {
        if (const auto* sv = std::get_if<std::string>(&ep->value)) {
          if (!sv->empty() && sv->rfind("local:", 0) != 0) {
            ep->value = iota::core::makePortableMediaPath(*sv, projectPath);
          }
        }
      }
    }
  }
}

inline std::vector<uint8_t> readAllBytes(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f.is_open()) return {};
  const auto sz = f.tellg();
  if (sz <= 0) return {};
  std::vector<uint8_t> out(static_cast<size_t>(sz));
  f.seekg(0, std::ios::beg);
  f.read(reinterpret_cast<char*>(out.data()), sz);
  return out;
}

inline bool supportsAdaptiveSwapInterval() noexcept {
#ifdef __EMSCRIPTEN__
  return false;
#else
  return glfwExtensionSupported("WGL_EXT_swap_control_tear") == GLFW_TRUE ||
         glfwExtensionSupported("GLX_EXT_swap_control_tear") == GLFW_TRUE ||
         glfwExtensionSupported("EGL_EXT_swap_control_tear") == GLFW_TRUE;
#endif
}

}  // namespace iota::studio
