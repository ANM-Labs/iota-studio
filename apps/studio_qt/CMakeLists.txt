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

add_executable(iota_studio_qt
  src/main.cpp
  src/theme_tokens.hpp
  src/theme_manager.hpp
  src/theme_manager.cpp
  src/svg_icon_engine.hpp
  src/svg_icon_engine.cpp
  src/preview_render_host.hpp
  src/preview_render_host.cpp
  src/viewport_gl_widget.hpp
  src/viewport_gl_widget.cpp
  src/workspace_dock_manager.hpp
  src/workspace_dock_manager.cpp
  src/timeline_widget.hpp
  src/timeline_widget.cpp
  src/graph_editor_widget.hpp
  src/graph_editor_widget.cpp
  src/qt_clipboard.hpp
  src/hierarchy_model.hpp
  src/hierarchy_model.cpp
  src/hierarchy_panel.hpp
  src/hierarchy_panel.cpp
  src/scrub_spin_box.hpp
  src/scrub_spin_box.cpp
  src/property_inspector_widget.hpp
  src/property_inspector_widget.cpp
  src/sound_keys_widget.hpp
  src/sound_keys_widget.cpp
  src/code_editor_widget.hpp
  src/code_editor_widget.cpp
  src/shader_editor_widget.hpp
  src/shader_editor_widget.cpp
  src/script_editor_widget.hpp
  src/script_editor_widget.cpp
  src/docs_widget.hpp
  src/docs_widget.cpp
  src/asset_browser_panel.hpp
  src/asset_browser_panel.cpp
  src/project_manager_dialog.hpp
  src/project_manager_dialog.cpp
  src/preferences_dialog.hpp
  src/preferences_dialog.cpp
  src/command_palette_dialog.hpp
  src/command_palette_dialog.cpp
  src/studio_main_window.hpp
  src/studio_main_window.cpp
)

if(IOTA_ENABLE_VIDEO_EXPORT)
  target_sources(iota_studio_qt PRIVATE
    src/export_render_runner.hpp
    src/export_render_runner.cpp
    src/export_video_dialog.hpp
    src/export_video_dialog.cpp
  )
endif()

set_target_properties(iota_studio_qt PROPERTIES
  AUTOMOC ON
)

target_compile_definitions(iota_studio_qt PRIVATE QT_NO_KEYWORDS)

target_link_libraries(iota_studio_qt
  PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    Qt6::Svg
    OpenGL::GL
    iota_core
    iota_model
    iota_preset_io
    iota_editor_core
    iota_audio
    iota_rhi
    iota_rhi_gl45
    iota_engine
    iota_script
)

if(IOTA_QT_USE_ADS)
  target_compile_definitions(iota_studio_qt PRIVATE IOTA_QT_USE_ADS=1)
  target_link_libraries(iota_studio_qt PRIVATE ads::qtadvanceddocking-qt6)
endif()

if(IOTA_ENABLE_VIDEO_EXPORT)
  target_compile_definitions(iota_studio_qt PRIVATE IOTA_ENABLE_VIDEO_EXPORT=1)
  target_link_libraries(iota_studio_qt PRIVATE iota_export)
endif()

if(IOTA_BUILD_MCP)
  target_compile_definitions(iota_studio_qt PRIVATE IOTA_ENABLE_MCP=1)
  target_link_libraries(iota_studio_qt PRIVATE iota_editor_core_mcp iota_mcp)
endif()

iota_configure_target(iota_studio_qt)

add_custom_command(TARGET iota_studio_qt POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/assets/templates"
    "$<TARGET_FILE_DIR:iota_studio_qt>/assets/templates"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_SOURCE_DIR}/assets/icon.png"
    "$<TARGET_FILE_DIR:iota_studio_qt>/assets/icon.png"
  COMMENT "Copying starter templates and icon for iota_studio_qt"
)
