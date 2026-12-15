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

#include "iota/model/keyframes.hpp"
#include "iota/model/scene.hpp"
#include "iota/preset_io/preset_io.hpp"
#include "iota/preset_io/project_manager.hpp"
#include "iota/script/lua_engine.hpp"

#include <filesystem>
#include <string_view>

namespace {

std::string_view findStarterCode(std::string_view filename) {
  for (const auto& s : iota::script::bundledStarterScripts()) {
    if (s.filename == filename) return s.code;
  }
  return {};
}

}  // namespace

TEST_CASE("Lua sandbox blocks unsafe stdlibs and infinite loops") {
  iota::model::Project proj = iota::model::createStarterProject();
  iota::script::ScriptContext ctx;
  ctx.project = &proj;
  ctx.maxInstructions = 50000;

  {
    const auto res = iota::script::runScript(
        "assert(io == nil)\n"
        "assert(os == nil)\n"
        "assert(dofile == nil)\n"
        "assert(loadfile == nil)\n"
        "assert(load == nil)\n"
        "log('sandbox ok')",
        ctx);
    CHECK(res.ok);
    CHECK(!res.mutated);
    REQUIRE(res.logs.size() == 1);
    CHECK(res.logs[0].text == "sandbox ok");
  }

  {
    const auto res = iota::script::runScript("while true do end", ctx);
    CHECK(!res.ok);
    CHECK(!res.mutated);
    CHECK(res.error.find("instruction budget") != std::string::npos);
  }
}

TEST_CASE("Lua error rolls back partial project mutations") {
  iota::model::Project proj = iota::model::createStarterProject();
  const std::string originalName = proj.metadata.name;
  proj.metadata.workAreaEndSec = 10.0;

  iota::script::ScriptContext ctx;
  ctx.project = &proj;

  const auto res = iota::script::runScript(
      "project.setName('Broken Name')\n"
      "project.setWorkArea(0, 99)\n"
      "error('boom')",
      ctx);

  CHECK(!res.ok);
  CHECK(!res.mutated);
  CHECK(proj.metadata.name == originalName);
  CHECK(proj.metadata.workAreaEndSec == doctest::Approx(10.0));
}

TEST_CASE("Starter script retime_outro.lua shifts outro keyframes, markers, and work area") {
  iota::model::Project proj = iota::model::createStarterProject();
  proj.metadata.workAreaStartSec = 0.0;
  proj.metadata.workAreaEndSec = 30.0;
  proj.metadata.markers.push_back({5.0, "Intro", 0});
  proj.metadata.markers.push_back({27.0, "Outro Fade", 1});

  // Keyframe at 2.0s (stays) and 28.0s (shifts +15.0s -> 43.0s)
  iota::model::Keyframe kEarly{2.0, 1.0f};
  iota::model::Keyframe kLate{28.0, 0.0f};
  iota::model::upsertKeyframe(
      proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, kEarly);
  iota::model::upsertKeyframe(
      proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, kLate);

  if (!proj.compositions.empty() && !proj.compositions[0].elements.empty()) {
    proj.compositions[0].elements[0].props.setFloat("outPointSec", 30.0f, -1.0f, 3600.0f, "9_timeline");
  }

  iota::script::ScriptContext ctx;
  ctx.project = &proj;
  ctx.audioDurationSec = 45.0;

  const auto code = findStarterCode("retime_outro.lua");
  REQUIRE(!code.empty());
  const auto res = iota::script::runScript(code, ctx, "retime_outro.lua");

  CHECK(res.ok);
  CHECK(res.mutated);
  CHECK(proj.metadata.workAreaEndSec == doctest::Approx(45.0));
  REQUIRE(proj.metadata.markers.size() == 2);
  CHECK(proj.metadata.markers[0].timeSec == doctest::Approx(5.0));
  CHECK(proj.metadata.markers[1].timeSec == doctest::Approx(42.0));

  REQUIRE(proj.desktopTracks.size() == 1);
  REQUIRE(proj.desktopTracks[0].keyframes.size() == 2);
  CHECK(proj.desktopTracks[0].keyframes[0].timeSec == doctest::Approx(2.0));
  CHECK(proj.desktopTracks[0].keyframes[1].timeSec == doctest::Approx(43.0));

  if (!proj.compositions.empty() && !proj.compositions[0].elements.empty()) {
    CHECK(proj.compositions[0].elements[0].props.getFloat("outPointSec", -1.0f) ==
          doctest::Approx(45.0f));
  }
}

TEST_CASE("retime_outro.lua retimes projects with unset work area and is idempotent") {
  iota::model::Project proj = iota::model::createStarterProject();
  proj.metadata.workAreaStartSec = -1.0;
  proj.metadata.workAreaEndSec = -1.0;
  proj.metadata.markers.push_back({10.0, "Drop", 0});
  proj.metadata.markers.push_back({190.0, "Outro", 1});

  // Old audio ~195.0s -> latest keyframe at 195.1s (195.0 + 0.1s tail).
  iota::model::upsertKeyframe(
      proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, {2.0, 1.0f});
  iota::model::upsertKeyframe(
      proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, {195.1, 0.0f});

  REQUIRE(!proj.compositions.empty());
  proj.compositions[0].props.setFloat("startOffsetSec", 190.0f, 0.0f, 36000.0f, "9_timeline");
  REQUIRE(!proj.compositions[0].elements.empty());
  auto& layer = proj.compositions[0].elements[0];
  layer.props.setFloat("inPointSec", 185.0f, 0.0f, 3600.0f, "9_timeline");
  layer.props.setFloat("outPointSec", 195.0f, -1.0f, 3600.0f, "9_timeline");

  iota::model::Element fx = iota::model::createDefaultElement(iota::model::ElementType::BlurEffect);
  fx.props.setFloat("inPointSec", 188.0f, 0.0f, 3600.0f, "9_timeline");
  layer.effects.push_back(std::move(fx));

  iota::script::ScriptContext ctx;
  ctx.project = &proj;
  ctx.audioDurationSec = 240.0;  // +45.0s delta

  const auto code = findStarterCode("retime_outro.lua");
  REQUIRE(!code.empty());
  const auto res1 = iota::script::runScript(code, ctx, "retime_outro.lua");
  CHECK(res1.ok);
  CHECK(res1.mutated);

  CHECK(proj.metadata.workAreaEndSec < 0.0);
  REQUIRE(proj.desktopTracks[0].keyframes.size() == 2);
  CHECK(proj.desktopTracks[0].keyframes[0].timeSec == doctest::Approx(2.0));
  CHECK(proj.desktopTracks[0].keyframes[1].timeSec == doctest::Approx(240.1));

  REQUIRE(proj.metadata.markers.size() == 2);
  CHECK(proj.metadata.markers[0].timeSec == doctest::Approx(10.0));
  CHECK(proj.metadata.markers[1].timeSec == doctest::Approx(235.0));

  CHECK(proj.compositions[0].props.getFloat("startOffsetSec", 0.0f) == doctest::Approx(235.0f));
  CHECK(layer.props.getFloat("inPointSec", 0.0f) == doctest::Approx(230.0f));
  CHECK(layer.props.getFloat("outPointSec", -1.0f) == doctest::Approx(240.0f));
  REQUIRE(layer.effects.size() == 1);
  CHECK(layer.effects[0].props.getFloat("inPointSec", 0.0f) == doctest::Approx(233.0f));

  // Second run with the same audio is a no-op.
  const auto res2 = iota::script::runScript(code, ctx, "retime_outro.lua");
  CHECK(res2.ok);
  CHECK(!res2.mutated);
}

TEST_CASE("retime_outro.lua aborts without mutating when outro keys would collide") {
  iota::model::Project proj = iota::model::createStarterProject();
  proj.metadata.workAreaStartSec = -1.0;
  proj.metadata.workAreaEndSec = -1.0;

  // Static keyframe at 120.0s, outro keyframe at 195.1s.
  // Shrinking to 125.0s (-70.0s) would move 195.1s -> 125.1s (ok),
  // shrinking to 110.0s (-85.0s) would move 195.1s -> 110.1s <= 120.0s (collision!).
  iota::model::upsertKeyframe(
      proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, {120.0, 1.0f});
  iota::model::upsertKeyframe(
      proj.desktopTracks, 0, 0, "opacity", iota::model::KeyframeValueType::Float, {195.1, 0.0f});

  iota::script::ScriptContext ctx;
  ctx.project = &proj;
  ctx.audioDurationSec = 110.0;

  const auto code = findStarterCode("retime_outro.lua");
  REQUIRE(!code.empty());
  const auto res = iota::script::runScript(code, ctx, "retime_outro.lua");
  CHECK(res.ok);
  CHECK(!res.mutated);
  CHECK(proj.desktopTracks[0].keyframes[1].timeSec == doctest::Approx(195.1));
  bool hasWarn = false;
  for (const auto& entry : res.logs) {
    if (entry.level == iota::script::ScriptLogEntry::Level::Warn) {
      hasWarn = true;
      break;
    }
  }
  CHECK(hasWarn);
}

TEST_CASE("All other bundled starter scripts execute cleanly and scriptsDirectory persists") {
  iota::model::Project proj = iota::model::createStarterProject();
  proj.metadata.workAreaStartSec = 0.0;
  proj.metadata.workAreaEndSec = 20.0;

  iota::script::ScriptContext ctx;
  ctx.project = &proj;
  ctx.audioDurationSec = 32.0;
  ctx.playheadTimeSec = 10.0;
  ctx.audioTitle = "Test Track";

  for (const char* name : {"fit_to_audio.lua", "markers_from_bpm.lua",
                           "shift_after_playhead.lua", "batch_accent_color.lua",
                           "scene_summary.lua"}) {
    const auto code = findStarterCode(name);
    REQUIRE(!code.empty());
    const auto res = iota::script::runScript(code, ctx, name);
    INFO("Starter script: " << name << " error: " << res.error);
    CHECK(res.ok);
  }

  // Verify ProjectLibrary scriptsDirectory round-trip + installStarterScripts
  const auto tmpDir = std::filesystem::temp_directory_path() / "iota_script_test_dir";
  std::error_code ec;
  std::filesystem::remove_all(tmpDir, ec);
  const int count = iota::script::installStarterScripts(tmpDir, true);
  CHECK(count == 6);

  const auto regPath = tmpDir / "projects.json";
  {
    iota::preset_io::ProjectLibrary lib;
    lib.setScriptsDirectory(tmpDir.string());
    REQUIRE(lib.save(regPath));
  }
  {
    iota::preset_io::ProjectLibrary lib2;
    REQUIRE(lib2.load(regPath));
    CHECK(lib2.scriptsDirectory() == tmpDir.string());
  }
  std::filesystem::remove_all(tmpDir, ec);
}

TEST_CASE("LiveScriptRuntime evaluates on_frame, uniforms, bars, markers, and timeout") {
  iota::script::LiveScriptRuntime rt;
  std::vector<float> bars{0.25f, 0.75f, 1.0f};
  std::vector<iota::model::TimelineMarker> markers{
      {0.0, "Intro", 0},
      {16.0, "Drop", 1},
  };

  iota::script::LiveFrameContext ctx;
  ctx.timeSec = 10.0;
  ctx.durationSec = 30.0;
  ctx.beat = 0.8f;
  ctx.soundKeys = {0.4f, 0.2f, 0.1f};
  ctx.bars = bars;
  ctx.markers = &markers;

  const auto tpl = iota::script::defaultLiveScriptTemplate();
  REQUIRE(rt.evaluateFrame(tpl, ctx));
  REQUIRE(rt.uniforms().count("u_outro") == 1);
  CHECK(rt.uniforms().at("u_outro").f[0] == doctest::Approx(0.0f));
  REQUIRE(rt.uniforms().count("u_energy") == 1);
  CHECK(rt.uniforms().at("u_energy").f[0] == doctest::Approx(0.6f));

  // At t=28.0s of 30.0s, outro progress in last 5s should be (28 - 25)/5 = 0.6
  ctx.timeSec = 28.0;
  REQUIRE(rt.evaluateFrame(tpl, ctx));
  CHECK(rt.uniforms().at("u_outro").f[0] == doctest::Approx(0.6f));

  // Test bar(), currentSection(), nextMarker(), Vec2/Vec4/Int
  const std::string customHook = R"lua(
    function on_frame(ctx)
      shader.setFloat("u_b2", ctx:bar(2))
      shader.setVec2("u_pair", ctx.progress, ctx.r1)
      shader.setVec4("u_tint", 1.0, 0.5, 0.25, 1.0)
      shader.setInt("u_flag", ctx:currentSection() == "Intro" and 1 or 0)
      local dt, lbl = ctx:nextMarker()
      if dt then shader.setFloat("u_next", dt) end
    end
  )lua";
  ctx.timeSec = 10.0;
  REQUIRE(rt.evaluateFrame(customHook, ctx));
  CHECK(rt.uniforms().at("u_b2").f[0] == doctest::Approx(0.75f));
  CHECK(rt.uniforms().at("u_pair").f[0] == doctest::Approx(10.0f / 30.0f));
  CHECK(rt.uniforms().at("u_tint").f[1] == doctest::Approx(0.5f));
  CHECK(rt.uniforms().at("u_flag").i == 1);
  CHECK(rt.uniforms().at("u_next").f[0] == doctest::Approx(6.0f));

  // Infinite loop inside on_frame aborts cleanly
  ctx.maxInstructions = 20000;
  CHECK(!rt.evaluateFrame("function on_frame(ctx) while true do end end", ctx));
  CHECK(rt.uniforms().empty());
  CHECK(rt.textOverrides().empty());
  CHECK(rt.lastError().find("instruction budget") != std::string::npos);
}

TEST_CASE("LiveScriptRuntime text.set, text.typewrite (UTF-8), and ctx.title/artist") {
  iota::script::LiveScriptRuntime rt;
  iota::script::LiveFrameContext ctx;
  ctx.timeSec = 3.0;
  ctx.durationSec = 10.0;
  ctx.trackTitle = "Tendencies feat. \xE3\x83\x8A\xE3\x83\xBC\xE3\x82\xB9";  // "Tendencies feat. ナース" (20 codepoints)
  ctx.trackArtist = "Aiyru & Ludicin";
  ctx.trackAlbum = "Single";

  const std::string hook = R"lua(
    function on_frame(ctx)
      text.set("Intro Song Title", text.typewrite(ctx.title, 0.90, "|"))
      text.set("Artist", ctx.artist)
      text.set("Full", text.typewrite(ctx.title, 1.0, "|"))
      text.set("Empty", text.typewrite(ctx.title, 0.0, "|"))
    end
  )lua";

  REQUIRE(rt.evaluateFrame(hook, ctx));
  REQUIRE(rt.textOverrides().count("Intro Song Title") == 1);
  // 0.90 * 20 = 18 codepoints -> "Tendencies feat. ナ|"
  CHECK(rt.textOverrides().at("Intro Song Title") == "Tendencies feat. \xE3\x83\x8A|");
  CHECK(rt.textOverrides().at("Artist") == "Aiyru & Ludicin");
  CHECK(rt.textOverrides().at("Full") == ctx.trackTitle);
  CHECK(rt.textOverrides().at("Empty") == "");

  // Native Text element includes typewriterReveal and typewriterCursor defaults
  const auto textEl = iota::model::createDefaultElement(iota::model::ElementType::Text);
  CHECK(textEl.props.getFloat("typewriterReveal", -1.0f) == doctest::Approx(1.0f));
  CHECK(textEl.props.getString("typewriterCursor", "") == "None");
}

TEST_CASE("LiveScript metadata round-trips through Project JSON serialization") {
  iota::model::Project proj = iota::model::createStarterProject();
  proj.metadata.liveScriptEnabled = true;
  proj.metadata.liveScriptCode = std::string(iota::script::defaultLiveScriptTemplate());

  const std::string json = iota::preset_io::serializeProjectToJsonString(proj);
  std::string err;
  const auto parsed = iota::preset_io::parseProjectJsonString(json, &err);
  REQUIRE(parsed.has_value());
  CHECK(parsed->metadata.liveScriptEnabled == true);
  CHECK(parsed->metadata.liveScriptCode == proj.metadata.liveScriptCode);
}

TEST_CASE("Lua layer:duplicate() and comp:addLayer() assign fresh _id and shift keyframe tracks") {
  iota::model::Project proj = iota::model::createStarterProject();
  REQUIRE(!proj.compositions.empty());
  REQUIRE(proj.compositions[0].elements.size() >= 2);

  const int origId0 = proj.compositions[0].elements[0].runtimeId();
  // Put a keyframe on element index 1 (0-based), then duplicate element index 0 (Lua 1-based layer 1).
  iota::model::upsertKeyframe(
      proj.desktopTracks, 0, 1, "opacity", iota::model::KeyframeValueType::Float, {3.0, 0.5f});

  iota::script::ScriptContext ctx;
  ctx.project = &proj;

  const auto res = iota::script::runScript(
      "local comp = project.comp(1)\n"
      "local dup = comp:layers()[1]:duplicate()\n"
      "local added = comp:addLayer('Image')\n"
      "assert(dup.index == 2)\n"
      "assert(added.index > 2)\n",
      ctx);

  INFO("Lua error: " << res.error);
  CHECK(res.ok);
  CHECK(res.mutated);
  REQUIRE(proj.compositions[0].elements.size() >= 3);
  const int dupId = proj.compositions[0].elements[1].runtimeId();
  const int addedId = proj.compositions[0].elements.back().runtimeId();
  CHECK(dupId > 0);
  CHECK(dupId != origId0);
  CHECK(addedId > 0);
  CHECK(addedId != dupId);
  REQUIRE(proj.desktopTracks.size() == 1);
  CHECK(proj.desktopTracks[0].elementIndex == 2);
}

TEST_CASE("LiveScriptRuntime reuses ctx table across repeated frame evaluations") {
  iota::script::LiveScriptRuntime rt;
  iota::script::LiveFrameContext ctx;
  ctx.durationSec = 20.0;
  const std::array<float, 4> bars{0.1f, 0.8f, 0.3f, 0.5f};
  ctx.bars = bars;
  const std::vector<iota::model::TimelineMarker> markers{{0.0, "Intro", 0}, {10.0, "Drop", 1}};
  ctx.markers = &markers;

  const char* hook = R"lua(
    function on_frame(ctx)
      shader.setFloat("u_t", ctx.time)
      shader.setFloat("u_b1", ctx:bar(1))
      shader.setInt("u_is_drop", ctx.currentSection() == "Drop" and 1 or 0)
    end
  )lua";

  ctx.timeSec = 1.0;
  REQUIRE(rt.evaluateFrame(hook, ctx));
  CHECK(rt.uniforms().at("u_t").f[0] == doctest::Approx(1.0f));
  CHECK(rt.uniforms().at("u_b1").f[0] == doctest::Approx(0.1f));
  CHECK(rt.uniforms().at("u_is_drop").i == 0);

  ctx.timeSec = 12.5;
  REQUIRE(rt.evaluateFrame(hook, ctx));
  CHECK(rt.uniforms().at("u_t").f[0] == doctest::Approx(12.5f));
  CHECK(rt.uniforms().at("u_is_drop").i == 1);
}
