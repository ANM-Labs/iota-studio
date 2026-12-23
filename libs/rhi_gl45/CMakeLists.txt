# Copyright (C) 2026 Vorlie
# This file is part of Iota Studio.
#
# Iota Studio is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# Iota Studio is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
#
# See the LICENSE file for the full license text.
# SPDX-License-Identifier: GPL-3.0-or-later

option(IOTA_RHI_GL45_USE_GLFW "Enable default GLFW OpenGL symbol resolver in iota_rhi_gl45" ON)

add_library(iota_rhi_gl45 STATIC
  src/gl_loader.cpp
  src/gl45_device.cpp
)

target_include_directories(iota_rhi_gl45
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(iota_rhi_gl45
  PUBLIC
    iota_rhi
  PRIVATE
    OpenGL::GL
)

if(IOTA_RHI_GL45_USE_GLFW)
  target_compile_definitions(iota_rhi_gl45 PRIVATE IOTA_RHI_GL45_USE_GLFW=1)
  target_link_libraries(iota_rhi_gl45 PRIVATE glfw)
endif()

iota_configure_target(iota_rhi_gl45)
