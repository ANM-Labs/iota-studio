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

#include "script_editor_panel.hpp"

#include "iota/core/utf8_path.hpp"

#include "ImGuiColorTextEdit.h"
#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace iota::studio {
namespace {

const ImTextEdit::LanguageDefinition& makeIotaLuaLanguageDef() {
  static const ImTextEdit::LanguageDefinition def = [] {
    ImTextEdit::LanguageDefinition lang = ImTextEdit::Lua();
    lang.mName = "Lua";
    auto addIdent = [&](const char* name, const char* doc) {
      lang.mIdentifiers.emplace(name, ImTextEdit::Identifier{doc});
    };
    addIdent("audio", "Iota audio table: duration(), time(), sampleRate(), channels(), title()");
    addIdent("project", "Iota project table: name(), workArea(), setWorkArea(), markers(), addMarker(), shiftMarkers(), comp()");
    addIdent("keyframes", "Iota keyframes table: trackCount(), tracks(), shift(fromT, dt), scale(s, e, newE), set(), clear()");
    addIdent("shader", "Live hook table: setFloat(name, v), setVec2(name, x, y), setVec4(name, x, y, z, w), setInt(name, v)");
    addIdent("on_frame", "Live hook callback: function on_frame(ctx) ... end");
    addIdent("log", "log(...) — prints an info line to the Script Console.");
    addIdent("warn", "warn(...) — prints a warning line to the Script Console.");
    return lang;
  }();
  return def;
}

bool hasLuaExtension(const std::filesystem::path& p) {
  std::string ext = iota::core::pathToUtf8(p.extension());
  for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return ext == ".lua";
}

ImTextEdit::TextEditor::ErrorMarkers parseLuaErrorMarkers(std::string_view err) {
  ImTextEdit::TextEditor::ErrorMarkers markers;
  if (err.empty()) return markers;
  // Lua errors look like: [string "script.lua"]:12: unexpected symbol ...
  const size_t colon1 = err.find(':');
  if (colon1 != std::string_view::npos) {
    size_t i = colon1 + 1;
    int line = 0;
    while (i < err.size() && std::isdigit(static_cast<unsigned char>(err[i]))) {
      line = line * 10 + (err[i] - '0');
      ++i;
    }
    if (line > 0 && i < err.size() && err[i] == ':') {
      markers.emplace(line, std::string(err));
    }
  }
  return markers;
}

}  // namespace

struct ScriptEditorPanel::Impl {
  ImTextEdit::TextEditor editor;
  ImTextEdit::TextEditor liveEditor;
  int activeMode = 0;  // 0 = Automation, 1 = Live Shader Hook
  std::string syncedLiveCode;
  bool liveInitialized = false;
  std::filesystem::path scriptsDir;
  std::filesystem::path activeFilePath;
  std::vector<std::filesystem::path> scriptFiles;
  std::vector<iota::script::ScriptLogEntry> consoleLogs;
  double lastElapsedMs = 0.0;
  bool lastRunOk = true;
  bool dirty = false;
  bool liveDirty = false;
  bool focused = false;
  char saveAsNameBuf[128] = "my_script.lua";
  bool openSaveAsPopup = false;

  Impl() {
    const auto& lang = makeIotaLuaLanguageDef();
    editor.SetLanguageDefinition(lang);
    editor.SetPalette(ImTextEdit::GetDarkPalette());
    editor.SetTabSize(2);
    editor.SetShowWhitespaces(false);
    editor.SetText(
        "-- Iota Studio Lua 5.4 Script\n"
        "log(\"Audio duration:\", string.format(\"%.2fs\", audio.duration()))\n");

    liveEditor.SetLanguageDefinition(lang);
    liveEditor.SetPalette(ImTextEdit::GetDarkPalette());
    liveEditor.SetTabSize(2);
    liveEditor.SetShowWhitespaces(false);
    liveEditor.SetText(std::string(iota::script::defaultLiveScriptTemplate()));
  }
};

ScriptEditorPanel::ScriptEditorPanel() : impl_(std::make_unique<Impl>()) {}
ScriptEditorPanel::~ScriptEditorPanel() = default;

void ScriptEditorPanel::setScriptsDirectory(const std::filesystem::path& dir) {
  impl_->scriptsDir = dir;
  refreshFileList();
}

const std::filesystem::path& ScriptEditorPanel::scriptsDirectory() const noexcept {
  return impl_->scriptsDir;
}

void ScriptEditorPanel::refreshFileList() {
  impl_->scriptFiles.clear();
  if (impl_->scriptsDir.empty()) return;
  std::error_code ec;
  if (!std::filesystem::exists(impl_->scriptsDir, ec)) return;
  for (const auto& entry : std::filesystem::directory_iterator(impl_->scriptsDir, ec)) {
    if (entry.is_regular_file(ec) && hasLuaExtension(entry.path())) {
      impl_->scriptFiles.push_back(entry.path());
    }
  }
  std::sort(impl_->scriptFiles.begin(), impl_->scriptFiles.end(),
            [](const auto& a, const auto& b) {
              return iota::core::pathToUtf8(a.filename()) < iota::core::pathToUtf8(b.filename());
            });
}

bool ScriptEditorPanel::loadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in.is_open()) return false;
  const auto sz = in.tellg();
  if (sz < 0) return false;
  std::string text(static_cast<size_t>(sz), '\0');
  in.seekg(0, std::ios::beg);
  if (sz > 0 && !in.read(text.data(), sz)) return false;

  impl_->editor.SetText(text);
  impl_->editor.SetErrorMarkers({});
  impl_->activeFilePath = path;
  impl_->dirty = false;
  const std::string fname = iota::core::pathToUtf8(path.filename());
  std::snprintf(impl_->saveAsNameBuf, sizeof(impl_->saveAsNameBuf), "%s", fname.c_str());
  return true;
}

void ScriptEditorPanel::newUntitled() {
  impl_->activeFilePath.clear();
  impl_->editor.SetErrorMarkers({});
  impl_->editor.SetText(
      "-- New Iota Studio Script\n"
      "local wa_s, wa_e = project.workArea()\n"
      "log(string.format(\"Work area: %.2fs .. %.2fs | Audio: %.2fs\", wa_s, wa_e, audio.duration()))\n");
  impl_->dirty = true;
}

void ScriptEditorPanel::appendRunResult(const iota::script::ScriptRunResult& result,
                                        const std::string& label) {
  impl_->lastElapsedMs = result.elapsedMs;
  impl_->lastRunOk = result.ok;
  impl_->consoleLogs.push_back({
      result.ok ? iota::script::ScriptLogEntry::Level::Info
                : iota::script::ScriptLogEntry::Level::Error,
      "--- " + label + (result.ok ? " (OK)" : " (FAILED)") + " ---",
  });
  for (const auto& entry : result.logs) {
    impl_->consoleLogs.push_back(entry);
  }
  if (impl_->consoleLogs.size() > 250) {
    impl_->consoleLogs.erase(impl_->consoleLogs.begin(),
                             impl_->consoleLogs.begin() + (impl_->consoleLogs.size() - 250));
  }
  impl_->editor.SetErrorMarkers(result.ok ? ImTextEdit::TextEditor::ErrorMarkers{}
                                          : parseLuaErrorMarkers(result.error));
}

bool ScriptEditorPanel::isFocused() const noexcept {
  return impl_->focused;
}

void ScriptEditorPanel::render(iota::model::Project& project,
                               bool& openWindow,
                               std::string_view liveScriptError,
                               ImFont* codeFont,
                               ScriptEditorActions& actions) {
  if (!openWindow) {
    impl_->focused = false;
    return;
  }

  ImGui::SetNextWindowSize(ImVec2(760.0f, 540.0f), ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Script Editor", &openWindow)) {
    impl_->focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    ImGui::End();
    return;
  }
  impl_->focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

  if (ImGui::BeginTabBar("##ScriptEditorModeTabs")) {
    if (ImGui::BeginTabItem("Automation")) {
      impl_->activeMode = 0;
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Live Shader Hook (on_frame)")) {
      impl_->activeMode = 1;
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }

  if (impl_->activeMode == 1) {
    if (!impl_->liveInitialized || impl_->syncedLiveCode != project.metadata.liveScriptCode) {
      const std::string& src = project.metadata.liveScriptCode;
      impl_->liveEditor.SetText(src.empty() ? std::string(iota::script::defaultLiveScriptTemplate()) : src);
      impl_->syncedLiveCode = src;
      impl_->liveInitialized = true;
      impl_->liveDirty = false;
    }

    bool enabled = project.metadata.liveScriptEnabled;
    if (ImGui::Checkbox("Enable Live Hook", &enabled)) {
      project.metadata.liveScriptEnabled = enabled;
      if (enabled && project.metadata.liveScriptCode.empty()) {
        project.metadata.liveScriptCode = impl_->liveEditor.GetText();
        impl_->syncedLiveCode = project.metadata.liveScriptCode;
      }
      actions.liveScriptModified = true;
      actions.statusMessage = enabled ? "Live Shader Hook enabled" : "Live Shader Hook disabled";
    }
    ImGui::SameLine();
    if (ImGui::Button("Apply Live (Ctrl+Enter)") ||
        (impl_->focused && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Enter, false))) {
      project.metadata.liveScriptCode = impl_->liveEditor.GetText();
      project.metadata.liveScriptEnabled = true;
      impl_->syncedLiveCode = project.metadata.liveScriptCode;
      impl_->liveDirty = false;
      actions.liveScriptModified = true;
      actions.statusMessage = "Applied Live Shader Hook";
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Example")) {
      impl_->liveEditor.SetText(std::string(iota::script::defaultLiveScriptTemplate()));
      impl_->liveDirty = true;
    }
    ImGui::SameLine();
    const bool isLiveLuaErr =
        project.metadata.liveScriptEnabled && !liveScriptError.empty() &&
        (liveScriptError.find("Live script") != std::string_view::npos ||
         liveScriptError.find("Lua") != std::string_view::npos ||
         liveScriptError.find("live_script.lua") != std::string_view::npos);
    if (isLiveLuaErr) {
      ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.42f, 1.0f), "(error)");
    } else if (project.metadata.liveScriptEnabled && !impl_->liveDirty) {
      ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.55f, 1.0f), "(active - OK)");
    } else {
      ImGui::TextDisabled(impl_->liveDirty ? "(unsaved edits)" : "(inactive)");
    }
    ImGui::TextDisabled("Runs every frame in preview & MP4 export. Bind uniforms via shader.setFloat/Vec2/Vec4/Int().");

    if (isLiveLuaErr) {
      impl_->liveEditor.SetErrorMarkers(parseLuaErrorMarkers(liveScriptError));
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.28f, 0.08f, 0.09f, 0.95f));
      if (ImGui::BeginChild("##LiveScriptErrorBanner", ImVec2(0.0f, 44.0f), true)) {
        const std::string errStr(liveScriptError);
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.55f, 1.0f), "Runtime Error: %s", errStr.c_str());
      }
      ImGui::EndChild();
      ImGui::PopStyleColor();
    } else {
      impl_->liveEditor.SetErrorMarkers({});
    }

    if (codeFont) ImGui::PushFont(codeFont);
    impl_->liveEditor.Render("##LuaLiveHookCode", ImVec2(0.0f, 0.0f), true);
    if (impl_->liveEditor.IsTextChanged()) {
      impl_->liveDirty = true;
    }
    if (codeFont) ImGui::PopFont();

    ImGui::End();
    return;
  }

  // Toolbar (Automation mode)
  if (ImGui::Button("Run (Ctrl+Enter)")) {
    actions.requestRun = true;
    actions.runCode = impl_->editor.GetText();
    actions.runChunkName = impl_->activeFilePath.empty()
                               ? "script.lua"
                               : iota::core::pathToUtf8(impl_->activeFilePath.filename());
  }
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
      ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    actions.requestRun = true;
    actions.runCode = impl_->editor.GetText();
    actions.runChunkName = impl_->activeFilePath.empty()
                               ? "script.lua"
                               : iota::core::pathToUtf8(impl_->activeFilePath.filename());
  }

  ImGui::SameLine();
  if (ImGui::Button("New")) {
    newUntitled();
  }

  ImGui::SameLine();
  const bool hasDir = !impl_->scriptsDir.empty();
  if (!hasDir) ImGui::BeginDisabled();
  if (ImGui::Button("Save")) {
    if (!impl_->activeFilePath.empty()) {
      std::ofstream out(impl_->activeFilePath, std::ios::binary | std::ios::trunc);
      const std::string text = impl_->editor.GetText();
      if (out.is_open()) {
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        impl_->dirty = false;
        actions.statusMessage = "Saved " + iota::core::pathToUtf8(impl_->activeFilePath.filename());
        refreshFileList();
      }
    } else {
      impl_->openSaveAsPopup = true;
    }
  }
  ImGui::SameLine();
  if (ImGui::Button("Save As...")) {
    impl_->openSaveAsPopup = true;
  }
  if (!hasDir) ImGui::EndDisabled();

  ImGui::SameLine();
  ImGui::SetNextItemWidth(200.0f);
  const std::string previewLabel =
      impl_->activeFilePath.empty()
          ? "(unsaved)"
          : iota::core::pathToUtf8(impl_->activeFilePath.filename()) + (impl_->dirty ? " *" : "");
  if (ImGui::BeginCombo("##ScriptFileCombo", previewLabel.c_str())) {
    refreshFileList();
    for (const auto& f : impl_->scriptFiles) {
      const std::string fname = iota::core::pathToUtf8(f.filename());
      const bool selected = (f == impl_->activeFilePath);
      if (ImGui::Selectable(fname.c_str(), selected)) {
        loadFile(f);
      }
    }
    if (impl_->scriptFiles.empty()) {
      ImGui::TextDisabled("No .lua files in folder");
    }
    ImGui::EndCombo();
  }

  ImGui::SameLine();
  if (ImGui::Button("Folder...")) {
    actions.requestChangeFolder = true;
  }

  if (!impl_->scriptsDir.empty()) {
    ImGui::TextDisabled("Scripts folder: %s", iota::core::pathToUtf8(impl_->scriptsDir).c_str());
  } else {
    ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f),
                       "No scripts folder configured. Click Folder... to choose one.");
  }

  const float totalH = ImGui::GetContentRegionAvail().y;
  const float consoleH = std::clamp(totalH * 0.30f, 110.0f, 220.0f);
  const float editorH = std::max(140.0f, totalH - consoleH - 28.0f);

  if (codeFont) ImGui::PushFont(codeFont);
  impl_->editor.Render("##LuaScriptCode", ImVec2(0.0f, editorH), true);
  if (impl_->editor.IsTextChanged()) {
    impl_->dirty = true;
  }
  if (codeFont) ImGui::PopFont();

  ImGui::Separator();
  ImGui::Text("Console");
  ImGui::SameLine();
  if (ImGui::SmallButton("Clear")) {
    impl_->consoleLogs.clear();
  }
  ImGui::SameLine();
  ImGui::TextDisabled("(last run: %.2f ms)", impl_->lastElapsedMs);

  ImGui::BeginChild("##LuaConsoleOut", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
  for (const auto& line : impl_->consoleLogs) {
    ImVec4 col(0.86f, 0.90f, 0.96f, 1.0f);
    if (line.level == iota::script::ScriptLogEntry::Level::Warn) {
      col = ImVec4(1.0f, 0.80f, 0.35f, 1.0f);
    } else if (line.level == iota::script::ScriptLogEntry::Level::Error) {
      col = ImVec4(1.0f, 0.42f, 0.42f, 1.0f);
    }
    ImGui::TextColored(col, "%s", line.text.c_str());
  }
  if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 8.0f) {
    ImGui::SetScrollHereY(1.0f);
  }
  ImGui::EndChild();

  if (impl_->openSaveAsPopup) {
    ImGui::OpenPopup("Save Script As");
    impl_->openSaveAsPopup = false;
  }
  if (ImGui::BeginPopupModal("Save Script As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted("Filename (.lua):");
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputText("##SaveScriptFilename", impl_->saveAsNameBuf, sizeof(impl_->saveAsNameBuf));
    if (ImGui::Button("Save", ImVec2(110.0f, 0.0f))) {
      std::string fname = impl_->saveAsNameBuf;
      if (!fname.empty()) {
        if (fname.size() < 4 || fname.substr(fname.size() - 4) != ".lua") {
          fname += ".lua";
        }
        std::error_code ec;
        std::filesystem::create_directories(impl_->scriptsDir, ec);
        const auto dst = impl_->scriptsDir / iota::core::pathFromUtf8(fname);
        std::ofstream out(dst, std::ios::binary | std::ios::trunc);
        const std::string text = impl_->editor.GetText();
        if (out.is_open()) {
          out.write(text.data(), static_cast<std::streamsize>(text.size()));
          impl_->activeFilePath = dst;
          impl_->dirty = false;
          refreshFileList();
          actions.statusMessage = "Saved " + fname;
        }
      }
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(110.0f, 0.0f))) {
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  ImGui::End();
}

}  // namespace iota::studio
