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
#include "iota/model/lrc_parser.hpp"
#include "iota/model/scene.hpp"
#include "iota/preset_io/preset_io.hpp"
#include "iota/script/lua_engine.hpp"

TEST_CASE("LRC parser handles standard timestamps, BOM, metadata, offset, and repeated choruses") {
  const std::string sample =
      "\xEF\xBB\xBF"
      "[ti:Silver Eclipse]\r\n"
      "[ar:ANM]\r\n"
      "[al:Aquarius]\r\n"
      "[offset:500]\r\n"
      "[00:05.50][00:25.50]Falling through the starlight\r\n"
      "[00:10.500]Second line here\r\n"
      "[00:15.50]\r\n";

  const auto doc = iota::model::parseLrc(sample, 8.0);
  CHECK(doc.title == "Silver Eclipse");
  CHECK(doc.artist == "ANM");
  CHECK(doc.album == "Aquarius");
  CHECK(doc.offsetMs == doctest::Approx(500.0));
  REQUIRE(doc.lines.size() == 3);

  // Positive [offset:500] shifts timestamps 0.5s earlier
  CHECK(doc.lines[0].startSec == doctest::Approx(5.0));
  CHECK(doc.lines[0].endSec == doctest::Approx(10.0));
  CHECK(doc.lines[0].text == "Falling through the starlight");

  CHECK(doc.lines[1].startSec == doctest::Approx(10.0));
  // Explicit blank timestamp at 15.50 - 0.50 = 15.0 stops line 1 cleanly
  CHECK(doc.lines[1].endSec == doctest::Approx(15.0));
  CHECK(doc.lines[1].text == "Second line here");

  CHECK(doc.lines[2].startSec == doctest::Approx(25.0));
  CHECK(doc.lines[2].text == "Falling through the starlight");

  // Active vs instrumental gap queries
  CHECK(iota::model::findActiveLyricLineIndex(doc, 4.0) == -1);
  CHECK(iota::model::findActiveLyricLineIndex(doc, 7.5) == 0);
  CHECK(iota::model::findActiveLyricLineIndex(doc, 18.0) == -1);
  CHECK(iota::model::findLatestLyricLineIndex(doc, 18.0) == 1);
  CHECK(iota::model::findActiveLyricLineIndex(doc, 26.0) == 2);
}

TEST_CASE("LRC parser handles Enhanced LRC (ELRC) word timings and dual-line UTF-8 translations") {
  const std::string elrc =
      "[00:10.00]<00:10.00>We <00:11.00>rise <00:12.00>tonight\n"
      "[00:15.00]\xE6\x98\x9F\xE3\x81\x8C\xE9\x99\x8D\xE3\x82\x8B\xE5\xA4\x9C\n"
      "[00:15.00]A night of falling stars\n";

  const auto doc = iota::model::parseLrc(elrc, 6.0);
  REQUIRE(doc.lines.size() == 2);

  // Enhanced LRC word spans
  CHECK(doc.lines[0].text == "We rise tonight");
  REQUIRE(doc.lines[0].words.size() == 3);
  CHECK(doc.lines[0].words[0].text == "We ");
  CHECK(doc.lines[0].words[1].text == "rise ");
  CHECK(doc.lines[0].words[2].text == "tonight");
  CHECK(iota::model::evaluateLyricLineProgress(doc.lines[0], 10.0) == doctest::Approx(0.0));
  CHECK(iota::model::evaluateLyricLineProgress(doc.lines[0], 11.0) == doctest::Approx(3.0 / 15.0));
  CHECK(iota::model::evaluateLyricLineProgress(doc.lines[0], 12.0) == doctest::Approx(8.0 / 15.0));
  CHECK(iota::model::evaluateLyricLineProgress(doc.lines[0], 15.0) == doctest::Approx(1.0));

  // Dual-line Japanese + English translation pairing
  CHECK(doc.lines[1].text == "\xE6\x98\x9F\xE3\x81\x8C\xE9\x99\x8D\xE3\x82\x8B\xE5\xA4\x9C");
  CHECK(doc.lines[1].secondaryText == "A night of falling stars");
}

TEST_CASE("Lyrics element presets, serialization round-trip, and Lua ctx.lyric fields") {
  auto proj = iota::model::createStarterProject();
  auto lyricsEl = iota::model::createDefaultElement(iota::model::ElementType::Lyrics);
  CHECK(lyricsEl.type == iota::model::ElementType::Lyrics);
  CHECK(lyricsEl.props.getString("lyricPreset", "") == "CinemaFade");

  // Apply every built-in preset and verify distinct behavior
  iota::model::applyLyricPreset(lyricsEl.props, "AppleMusicFlow");
  CHECK(lyricsEl.props.getString("layoutMode", "") == "AppleMusicScroll");
  CHECK(lyricsEl.props.getInt("visibleLinesBefore", 0) == 2);

  iota::model::applyLyricPreset(lyricsEl.props, "KaraokeSweep");
  CHECK(lyricsEl.props.getString("highlightMode", "") == "KaraokeSweep");
  CHECK(lyricsEl.props.getString("layoutMode", "") == "DualLine");

  iota::model::applyLyricPreset(lyricsEl.props, "Typewriter");
  CHECK(lyricsEl.props.getString("enterStyle", "") == "Typewriter");
  CHECK(lyricsEl.props.getString("typewriterCursor", "") == "Bar");

  proj.compositions[0].elements.push_back(lyricsEl);
  const std::string json = iota::preset_io::serializeProjectToJsonString(proj);
  std::string err;
  const auto parsed = iota::preset_io::parseProjectJsonString(json, &err);
  REQUIRE(parsed.has_value());
  CHECK(parsed->compositions[0].elements.back().type == iota::model::ElementType::Lyrics);
  CHECK(parsed->compositions[0].elements.back().props.getString("lyricPreset", "") == "Typewriter");

  // Lua live hook receives ctx.lyric, ctx.nextLyric, ctx.lyricProgress
  iota::script::LiveScriptRuntime rt;
  iota::script::LiveFrameContext lctx;
  lctx.activeLyric = "Falling through the starlight";
  lctx.nextLyric = "Second line here";
  lctx.lyricProgress = 0.65;
  REQUIRE(rt.evaluateFrame(
      "function on_frame(ctx)\n"
      "  shader.setFloat('u_lp', ctx.lyricProgress)\n"
      "  text.set('Echo', ctx.lyric .. ' / ' .. ctx.nextLyric)\n"
      "end\n",
      lctx));
  CHECK(rt.uniforms().at("u_lp").f[0] == doctest::Approx(0.65f));
  CHECK(rt.textOverrides().at("Echo") == "Falling through the starlight / Second line here");
}

TEST_CASE("Lyricsfile YAML (.lyricsfile.yaml v1.0) auto-detection, word timing, escapes, and instrumental") {
  const std::string yaml = R"yaml(version: "1.0"

metadata:
  title: "GIRLS"
  artist: "K/DA; DJ Sona"
  album: "FIRESTARTER"
  duration_ms: 124853
  offset_ms: 100
  language: "en"
  instrumental: false

lines:
  - text: "Girls will be \"girls\", yeah"
    start_ms: 7840
    end_ms: 11200
    words:
      - text: "Girls "
        start_ms: 7840
        end_ms: 8320
      - text: 'will '
        start_ms: 8320
        end_ms: 8580
      - text: "be \"girls\", yeah"
        start_ms: 8580
        end_ms: 11200

  - text: 'We''ll crash a car'
    start_ms: 11270
    end_ms: 15550

plain: |
  [Verse 1]
  Girls will be girls
)yaml";

  // Auto-detected transparently via parseLrc()
  const auto doc = iota::model::parseLrc(yaml, 8.0);
  CHECK(doc.title == "GIRLS");
  CHECK(doc.artist == "K/DA; DJ Sona");
  CHECK(doc.album == "FIRESTARTER");
  CHECK(doc.offsetMs == doctest::Approx(100.0));
  REQUIRE(doc.lines.size() == 2);

  // offset_ms=100 shifts 7840ms -> 7.74s, 11200ms -> 11.10s
  CHECK(doc.lines[0].text == "Girls will be \"girls\", yeah");
  CHECK(doc.lines[0].startSec == doctest::Approx(7.74));
  CHECK(doc.lines[0].endSec == doctest::Approx(11.10));
  REQUIRE(doc.lines[0].words.size() == 3);
  CHECK(doc.lines[0].words[0].text == "Girls ");
  CHECK(doc.lines[0].words[0].startSec == doctest::Approx(7.74));
  CHECK(doc.lines[0].words[0].endSec == doctest::Approx(8.22));
  CHECK(doc.lines[0].words[1].text == "will ");
  CHECK(doc.lines[0].words[2].text == "be \"girls\", yeah");

  // Single-quoted '' escape
  CHECK(doc.lines[1].text == "We'll crash a car");
  CHECK(doc.lines[1].startSec == doctest::Approx(11.17));
  CHECK(doc.lines[1].endSec == doctest::Approx(15.45));

  // Instrumental flag yields empty lines cleanly
  const std::string instYaml =
      "version: \"1.0\"\n"
      "metadata:\n"
      "  title: \"Intro\"\n"
      "  instrumental: true\n"
      "lines:\n"
      "  - text: \"Ignored\"\n"
      "    start_ms: 1000\n";
  const auto instDoc = iota::model::parseLrc(instYaml);
  CHECK(instDoc.title == "Intro");
  CHECK(instDoc.lines.empty());
}
