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
#include "iota/script/lua_engine.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct ImFont;

namespace iota::studio {

struct ScriptEditorActions {
  bool requestRun = false;
  std::string runChunkName;
  std::string runCode;
  bool requestChangeFolder = false;
  bool requestInstallStarters = false;
  bool liveScriptModified = false;
  std::string statusMessage;
};

/// Dockable Lua 5.4 script editor & console backed by ImGuiColorTextEdit.
class ScriptEditorPanel {
 public:
  ScriptEditorPanel();
  ~ScriptEditorPanel();

  ScriptEditorPanel(const ScriptEditorPanel&) = delete;
  ScriptEditorPanel& operator=(const ScriptEditorPanel&) = delete;

  void setScriptsDirectory(const std::filesystem::path& dir);
  [[nodiscard]] const std::filesystem::path& scriptsDirectory() const noexcept;
  void refreshFileList();

  bool loadFile(const std::filesystem::path& path);
  void newUntitled();
  void appendRunResult(const iota::script::ScriptRunResult& result, const std::string& label);

  [[nodiscard]] bool isFocused() const noexcept;

  void render(iota::model::Project& project,
              bool& openWindow,
              std::string_view liveScriptError,
              ImFont* codeFont,
              ScriptEditorActions& actions);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace iota::studio
