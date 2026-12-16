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

#include "iota/model/lrc_parser.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace iota::model {

namespace {

std::string_view trimSpaces(std::string_view sv) noexcept {
  while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) {
    sv.remove_prefix(1);
  }
  while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) {
    sv.remove_suffix(1);
  }
  return sv;
}

bool parseTimestampCore(std::string_view inner, double& outSec) noexcept {
  // Accepts mm:ss, mm:ss.xx, mm:ss.xxx, mm:ss:xx (common LRC variant)
  const size_t colon = inner.find(':');
  if (colon == std::string_view::npos || colon == 0 || colon + 1 >= inner.size()) {
    return false;
  }

  double minutes = 0.0;
  for (size_t i = 0; i < colon; ++i) {
    const unsigned char c = static_cast<unsigned char>(inner[i]);
    if (!std::isdigit(c)) return false;
    minutes = minutes * 10.0 + static_cast<double>(c - '0');
  }

  const std::string_view rest = inner.substr(colon + 1);
  size_t fracSep = rest.find('.');
  if (fracSep == std::string_view::npos) {
    fracSep = rest.find(':');
  }

  const std::string_view secPart = (fracSep == std::string_view::npos) ? rest : rest.substr(0, fracSep);
  if (secPart.empty()) return false;
  double seconds = 0.0;
  for (char ch : secPart) {
    const unsigned char c = static_cast<unsigned char>(ch);
    if (!std::isdigit(c)) return false;
    seconds = seconds * 10.0 + static_cast<double>(c - '0');
  }

  double frac = 0.0;
  if (fracSep != std::string_view::npos && fracSep + 1 < rest.size()) {
    const std::string_view fracPart = rest.substr(fracSep + 1);
    double denom = 1.0;
    for (char ch : fracPart) {
      const unsigned char c = static_cast<unsigned char>(ch);
      if (!std::isdigit(c)) return false;
      frac = frac * 10.0 + static_cast<double>(c - '0');
      denom *= 10.0;
    }
    if (denom > 1.0) {
      frac /= denom;
    }
  }

  outSec = minutes * 60.0 + seconds + frac;
  return std::isfinite(outSec) && outSec >= 0.0;
}

bool parseMetadataTag(std::string_view inner, LrcDocument& doc) {
  const size_t colon = inner.find(':');
  if (colon == std::string_view::npos || colon == 0) return false;

  std::string key(inner.substr(0, colon));
  for (char& c : key) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  const std::string_view val = trimSpaces(inner.substr(colon + 1));

  if (key == "ti") {
    doc.title = std::string(val);
    return true;
  }
  if (key == "ar") {
    doc.artist = std::string(val);
    return true;
  }
  if (key == "al") {
    doc.album = std::string(val);
    return true;
  }
  if (key == "by") {
    doc.author = std::string(val);
    return true;
  }
  if (key == "offset") {
    if (!val.empty()) {
      std::string numStr(val);
      char* endPtr = nullptr;
      const double ms = std::strtod(numStr.c_str(), &endPtr);
      if (endPtr != numStr.c_str() && std::isfinite(ms)) {
        doc.offsetMs = ms;
      }
    }
    return true;
  }
  // Ignore other known LRC ID tags (length, re, ve, tool) cleanly so they aren't treated as lyric text.
  if (key == "length" || key == "re" || key == "ve" || key == "tool" || key == "la") {
    return true;
  }
  return false;
}

/// Parses inline Enhanced LRC `<mm:ss.xx>` word spans out of `rawText`.
/// Produces clean display text (with `<...>` stripped) and optional word vector.
void parseEnhancedWords(std::string_view rawText,
                        double lineStartSec,
                        double offsetSec,
                        std::string& outCleanText,
                        std::vector<LyricWord>& outWords) {
  outCleanText.clear();
  outWords.clear();

  size_t pos = 0;
  bool foundAnyTag = false;
  double currentWordStart = lineStartSec;
  std::string currentWordBuf;

  while (pos < rawText.size()) {
    if (rawText[pos] == '<') {
      const size_t close = rawText.find('>', pos + 1);
      if (close != std::string_view::npos) {
        double tagSec = 0.0;
        const std::string_view inner = trimSpaces(rawText.substr(pos + 1, close - pos - 1));
        if (parseTimestampCore(inner, tagSec)) {
          tagSec = std::max(0.0, tagSec - offsetSec);
          if (foundAnyTag || !currentWordBuf.empty()) {
            LyricWord w;
            w.startSec = currentWordStart;
            w.endSec = std::max(currentWordStart, tagSec);
            w.text = currentWordBuf;
            if (!w.text.empty()) {
              outWords.push_back(std::move(w));
            }
            currentWordBuf.clear();
          }
          foundAnyTag = true;
          currentWordStart = tagSec;
          pos = close + 1;
          continue;
        }
      }
    }
    currentWordBuf.push_back(rawText[pos]);
    outCleanText.push_back(rawText[pos]);
    ++pos;
  }

  if (foundAnyTag) {
    if (!currentWordBuf.empty()) {
      LyricWord w;
      w.startSec = currentWordStart;
      w.endSec = currentWordStart;  // Filled from line endSec after sorting
      w.text = std::move(currentWordBuf);
      outWords.push_back(std::move(w));
    }
  } else {
    outWords.clear();
  }
}

size_t countUtf8Codepoints(std::string_view sv) noexcept {
  size_t n = 0;
  for (unsigned char c : sv) {
    if ((c & 0xC0u) != 0x80u) ++n;
  }
  return n;
}

bool looksLikeLyricsFileYaml(std::string_view input) noexcept {
  size_t pos = 0;
  int checkedLines = 0;
  while (pos < input.size() && checkedLines < 12) {
    size_t nl = input.find('\n', pos);
    if (nl == std::string_view::npos) nl = input.size();
    const std::string_view line = trimSpaces(input.substr(pos, nl - pos));
    pos = (nl < input.size()) ? (nl + 1) : input.size();
    if (line.empty() || line.front() == '#' || line == "---") continue;
    ++checkedLines;
    if (line.front() == '[') return false;
    if (line.rfind("version:", 0) == 0 ||
        line.rfind("metadata:", 0) == 0 ||
        line.rfind("lines:", 0) == 0) {
      return true;
    }
  }
  return false;
}

std::string parseYamlScalarString(std::string_view raw) {
  raw = trimSpaces(raw);
  if (raw.empty()) return {};

  if (raw.front() == '"') {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 1; i < raw.size(); ++i) {
      const char c = raw[i];
      if (c == '\\' && i + 1 < raw.size()) {
        const char next = raw[++i];
        switch (next) {
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          default: out.push_back(next); break;
        }
      } else if (c == '"') {
        break;
      } else {
        out.push_back(c);
      }
    }
    return out;
  }

  if (raw.front() == '\'') {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 1; i < raw.size(); ++i) {
      if (raw[i] == '\'') {
        if (i + 1 < raw.size() && raw[i + 1] == '\'') {
          out.push_back('\'');
          ++i;
        } else {
          break;
        }
      } else {
        out.push_back(raw[i]);
      }
    }
    return out;
  }

  // Unquoted scalar: strip trailing comment (` # ...`) if present
  for (size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] == '#' && (i == 0 || raw[i - 1] == ' ' || raw[i - 1] == '\t')) {
      raw = trimSpaces(raw.substr(0, i));
      break;
    }
  }
  if (raw == "null" || raw == "~") return {};
  return std::string(raw);
}

bool parseYamlNumber(std::string_view raw, double& outVal) noexcept {
  const std::string s = parseYamlScalarString(raw);
  if (s.empty()) return false;
  char* endPtr = nullptr;
  const double v = std::strtod(s.c_str(), &endPtr);
  if (endPtr == s.c_str() || !std::isfinite(v)) return false;
  outVal = v;
  return true;
}

bool parseYamlBool(std::string_view raw, bool defaultVal) noexcept {
  std::string s = parseYamlScalarString(raw);
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (s == "true" || s == "yes" || s == "1") return true;
  if (s == "false" || s == "no" || s == "0") return false;
  return defaultVal;
}

bool splitYamlKeyValue(std::string_view content, std::string_view& outKey, std::string_view& outVal) noexcept {
  const size_t colon = content.find(':');
  if (colon == std::string_view::npos || colon == 0) return false;
  // Require colon at end of line or followed by whitespace (avoid splitting inside URLs/timestamps)
  if (colon + 1 < content.size() && content[colon + 1] != ' ' && content[colon + 1] != '\t') {
    return false;
  }
  outKey = trimSpaces(content.substr(0, colon));
  outVal = (colon + 1 < content.size()) ? trimSpaces(content.substr(colon + 1)) : std::string_view{};
  return !outKey.empty();
}

}  // namespace

LrcDocument parseLyricsFileYaml(std::string_view input, double maxLineHoldSec) {
  LrcDocument doc;
  if (input.empty()) return doc;

  // Strip UTF-8 BOM if present.
  if (input.size() >= 3 &&
      static_cast<unsigned char>(input[0]) == 0xEF &&
      static_cast<unsigned char>(input[1]) == 0xBB &&
      static_cast<unsigned char>(input[2]) == 0xBF) {
    input.remove_prefix(3);
  }

  enum class Section { None, Metadata, Lines, Plain };
  Section section = Section::None;
  bool instrumental = false;

  struct RawWord {
    std::string text;
    double startMs = -1.0;
    double endMs = -1.0;
  };
  struct RawLine {
    std::string text;
    double startMs = -1.0;
    double endMs = -1.0;
    std::vector<RawWord> words;
    size_t order = 0;
  };

  std::vector<RawLine> rawLines;
  int lineItemIndent = -1;
  int wordsSectionIndent = -1;
  int wordItemIndent = -1;
  bool inWords = false;

  size_t pos = 0;
  while (pos < input.size()) {
    size_t nl = input.find('\n', pos);
    if (nl == std::string_view::npos) nl = input.size();
    std::string_view rawLine = input.substr(pos, nl - pos);
    pos = (nl < input.size()) ? (nl + 1) : input.size();
    if (!rawLine.empty() && rawLine.back() == '\r') rawLine.remove_suffix(1);

    // Measure leading spaces
    int indent = 0;
    while (indent < static_cast<int>(rawLine.size()) && rawLine[static_cast<size_t>(indent)] == ' ') {
      ++indent;
    }
    const std::string_view trimmed = trimSpaces(rawLine);
    if (trimmed.empty() || trimmed.front() == '#' || trimmed == "---" || trimmed == "...") {
      continue;
    }

    // Top-level section header (indent == 0)
    if (indent == 0 && trimmed.front() != '-') {
      inWords = false;
      wordsSectionIndent = -1;
      wordItemIndent = -1;
      std::string_view key, val;
      if (splitYamlKeyValue(trimmed, key, val)) {
        if (key == "metadata") {
          section = Section::Metadata;
        } else if (key == "lines") {
          section = Section::Lines;
        } else if (key == "plain") {
          section = Section::Plain;
        } else {
          section = Section::None;
        }
      }
      continue;
    }

    if (section == Section::Metadata) {
      std::string_view key, val;
      if (splitYamlKeyValue(trimmed, key, val)) {
        if (key == "title") doc.title = parseYamlScalarString(val);
        else if (key == "artist") doc.artist = parseYamlScalarString(val);
        else if (key == "album") doc.album = parseYamlScalarString(val);
        else if (key == "instrumental") instrumental = parseYamlBool(val, false);
        else if (key == "offset_ms") {
          double off = 0.0;
          if (parseYamlNumber(val, off)) doc.offsetMs = off;
        }
      }
      continue;
    }

    if (section != Section::Lines) {
      continue;
    }

    // Inside `lines:`
    const bool isSeqItem = (trimmed.front() == '-' && (trimmed.size() == 1 || trimmed[1] == ' ' || trimmed[1] == '\t'));
    if (inWords && indent <= wordsSectionIndent && !(isSeqItem && indent == wordItemIndent)) {
      inWords = false;
      wordItemIndent = -1;
    }

    if (isSeqItem) {
      const std::string_view afterDash = (trimmed.size() > 1) ? trimSpaces(trimmed.substr(1)) : std::string_view{};
      if (inWords && (wordItemIndent < 0 || indent >= wordItemIndent)) {
        if (wordItemIndent < 0) wordItemIndent = indent;
        if (!rawLines.empty()) {
          rawLines.back().words.push_back(RawWord{});
          std::string_view key, val;
          if (splitYamlKeyValue(afterDash, key, val)) {
            auto& w = rawLines.back().words.back();
            if (key == "text") w.text = parseYamlScalarString(val);
            else if (key == "start_ms") parseYamlNumber(val, w.startMs);
            else if (key == "end_ms") parseYamlNumber(val, w.endMs);
          }
        }
      } else {
        inWords = false;
        wordsSectionIndent = -1;
        wordItemIndent = -1;
        if (lineItemIndent < 0) lineItemIndent = indent;
        RawLine rl;
        rl.order = rawLines.size();
        std::string_view key, val;
        if (splitYamlKeyValue(afterDash, key, val)) {
          if (key == "text") rl.text = parseYamlScalarString(val);
          else if (key == "start_ms") parseYamlNumber(val, rl.startMs);
          else if (key == "end_ms") parseYamlNumber(val, rl.endMs);
        }
        rawLines.push_back(std::move(rl));
      }
      continue;
    }

    // Continuation key: value inside current word or current line
    std::string_view key, val;
    if (!splitYamlKeyValue(trimmed, key, val) || rawLines.empty()) continue;

    if (inWords && !rawLines.back().words.empty()) {
      auto& w = rawLines.back().words.back();
      if (key == "text") w.text = parseYamlScalarString(val);
      else if (key == "start_ms") parseYamlNumber(val, w.startMs);
      else if (key == "end_ms") parseYamlNumber(val, w.endMs);
    } else {
      auto& rl = rawLines.back();
      if (key == "text") rl.text = parseYamlScalarString(val);
      else if (key == "start_ms") parseYamlNumber(val, rl.startMs);
      else if (key == "end_ms") parseYamlNumber(val, rl.endMs);
      else if (key == "words") {
        inWords = true;
        wordsSectionIndent = indent;
        wordItemIndent = -1;
      }
    }
  }

  if (instrumental || rawLines.empty()) {
    return doc;
  }

  const double offsetSec = doc.offsetMs * 0.001;
  std::stable_sort(rawLines.begin(), rawLines.end(), [](const RawLine& a, const RawLine& b) {
    if (std::abs(a.startMs - b.startMs) > 1e-3) return a.startMs < b.startMs;
    return a.order < b.order;
  });

  std::vector<LyricLine> merged;
  merged.reserve(rawLines.size());
  for (const auto& rl : rawLines) {
    if (rl.startMs < 0.0) continue;
    const std::string cleanText(trimSpaces(rl.text));
    if (cleanText.empty()) continue;

    const double startSec = std::max(0.0, rl.startMs * 0.001 - offsetSec);
    const double endSec = (rl.endMs >= rl.startMs)
                              ? std::max(startSec, rl.endMs * 0.001 - offsetSec)
                              : startSec;

    if (!merged.empty() &&
        std::abs(merged.back().startSec - startSec) <= 0.020 &&
        merged.back().secondaryText.empty()) {
      merged.back().secondaryText = cleanText;
      continue;
    }

    LyricLine ll;
    ll.startSec = startSec;
    ll.endSec = endSec;
    ll.text = cleanText;
    ll.words.reserve(rl.words.size());
    for (const auto& rw : rl.words) {
      if (rw.startMs < 0.0 || rw.text.empty()) continue;
      LyricWord w;
      w.text = rw.text;
      w.startSec = std::max(0.0, rw.startMs * 0.001 - offsetSec);
      w.endSec = (rw.endMs >= rw.startMs) ? std::max(w.startSec, rw.endMs * 0.001 - offsetSec) : w.startSec;
      ll.words.push_back(std::move(w));
    }
    merged.push_back(std::move(ll));
  }

  const double safeMaxHold = std::max(0.5, maxLineHoldSec);
  for (size_t i = 0; i < merged.size(); ++i) {
    auto& cur = merged[i];
    if (cur.endSec <= cur.startSec + 1e-6) {
      if (i + 1 < merged.size()) {
        const double gap = merged[i + 1].startSec - cur.startSec;
        cur.endSec = cur.startSec + std::min(std::max(gap, 0.1), safeMaxHold);
      } else {
        cur.endSec = cur.startSec + std::min(safeMaxHold, 6.0);
      }
    }
    for (size_t w = 0; w < cur.words.size(); ++w) {
      if (cur.words[w].endSec <= cur.words[w].startSec + 1e-6) {
        if (w + 1 < cur.words.size()) {
          cur.words[w].endSec = std::max(cur.words[w].startSec, cur.words[w + 1].startSec);
        } else {
          cur.words[w].endSec = std::max(cur.words[w].startSec, cur.endSec);
        }
      }
    }
  }

  doc.lines = std::move(merged);
  return doc;
}

LrcDocument parseLrc(std::string_view input, double maxLineHoldSec) {
  LrcDocument doc;
  if (input.empty()) return doc;

  // Strip UTF-8 BOM if present.
  if (input.size() >= 3 &&
      static_cast<unsigned char>(input[0]) == 0xEF &&
      static_cast<unsigned char>(input[1]) == 0xBB &&
      static_cast<unsigned char>(input[2]) == 0xBF) {
    input.remove_prefix(3);
  }

  if (looksLikeLyricsFileYaml(input)) {
    return parseLyricsFileYaml(input, maxLineHoldSec);
  }

  struct RawEntry {
    double startSec = 0.0;
    size_t order = 0;
    std::string rawText;
  };
  std::vector<RawEntry> rawEntries;
  size_t orderCounter = 0;

  // First pass: collect metadata (including [offset:]) and raw timestamped lines.
  size_t pos = 0;
  while (pos < input.size()) {
    size_t nl = input.find('\n', pos);
    if (nl == std::string_view::npos) nl = input.size();
    std::string_view line = input.substr(pos, nl - pos);
    pos = (nl < input.size()) ? (nl + 1) : input.size();

    line = trimSpaces(line);
    if (line.empty()) continue;

    std::vector<double> lineTimestamps;
    size_t cursor = 0;
    bool consumedMetadata = false;

    while (cursor < line.size() && line[cursor] == '[') {
      const size_t close = line.find(']', cursor + 1);
      if (close == std::string_view::npos) break;
      const std::string_view inner = trimSpaces(line.substr(cursor + 1, close - cursor - 1));
      double ts = 0.0;
      if (parseTimestampCore(inner, ts)) {
        lineTimestamps.push_back(ts);
        cursor = close + 1;
      } else if (lineTimestamps.empty() && parseMetadataTag(inner, doc)) {
        consumedMetadata = true;
        cursor = close + 1;
      } else {
        break;
      }
    }

    if (lineTimestamps.empty()) {
      (void)consumedMetadata;
      continue;
    }

    const std::string_view textPart = trimSpaces(line.substr(cursor));
    for (double ts : lineTimestamps) {
      rawEntries.push_back({ts, orderCounter++, std::string(textPart)});
    }
  }

  if (rawEntries.empty()) return doc;

  // Per LRC specification, positive [offset:+ms] shifts timestamps earlier (subtracts offset).
  const double offsetSec = doc.offsetMs * 0.001;
  for (auto& e : rawEntries) {
    e.startSec = std::max(0.0, e.startSec - offsetSec);
  }

  std::stable_sort(rawEntries.begin(), rawEntries.end(), [](const RawEntry& a, const RawEntry& b) {
    if (std::abs(a.startSec - b.startSec) > 1e-6) return a.startSec < b.startSec;
    return a.order < b.order;
  });

  // Merge consecutive entries with identical timestamps (within 20ms) into primary + secondary translation,
  // and handle empty timestamp lines as explicit end-of-previous-line markers.
  std::vector<LyricLine> merged;
  merged.reserve(rawEntries.size());
  for (const auto& e : rawEntries) {
    if (e.rawText.empty()) {
      // Explicit blank timestamp acts as a clean stop cue for the previous line.
      if (!merged.empty() && merged.back().endSec <= merged.back().startSec + 1e-6) {
        merged.back().endSec = std::max(merged.back().startSec, e.startSec);
      }
      continue;
    }

    std::string cleanText;
    std::vector<LyricWord> words;
    parseEnhancedWords(e.rawText, e.startSec, offsetSec, cleanText, words);
    cleanText = std::string(trimSpaces(cleanText));
    if (cleanText.empty()) continue;

    if (!merged.empty() &&
        std::abs(merged.back().startSec - e.startSec) <= 0.020 &&
        merged.back().secondaryText.empty()) {
      merged.back().secondaryText = std::move(cleanText);
      continue;
    }

    LyricLine ll;
    ll.startSec = e.startSec;
    ll.endSec = e.startSec;
    ll.text = std::move(cleanText);
    ll.words = std::move(words);
    merged.push_back(std::move(ll));
  }

  const double safeMaxHold = std::max(0.5, maxLineHoldSec);
  for (size_t i = 0; i < merged.size(); ++i) {
    auto& cur = merged[i];
    if (cur.endSec <= cur.startSec + 1e-6) {
      if (i + 1 < merged.size()) {
        const double gap = merged[i + 1].startSec - cur.startSec;
        cur.endSec = cur.startSec + std::min(std::max(gap, 0.1), safeMaxHold);
      } else {
        cur.endSec = cur.startSec + std::min(safeMaxHold, 6.0);
      }
    }
    // Finalize ELRC word end times.
    for (size_t w = 0; w < cur.words.size(); ++w) {
      if (cur.words[w].endSec <= cur.words[w].startSec + 1e-6) {
        if (w + 1 < cur.words.size()) {
          cur.words[w].endSec = std::max(cur.words[w].startSec, cur.words[w + 1].startSec);
        } else {
          cur.words[w].endSec = std::max(cur.words[w].startSec, cur.endSec);
        }
      }
    }
  }

  doc.lines = std::move(merged);
  return doc;
}

int findLatestLyricLineIndex(const LrcDocument& doc, double timeSec) noexcept {
  if (doc.lines.empty() || timeSec < doc.lines.front().startSec) {
    return -1;
  }
  const auto it = std::upper_bound(
      doc.lines.begin(), doc.lines.end(), timeSec,
      [](double t, const LyricLine& l) { return t < l.startSec; });
  if (it == doc.lines.begin()) return -1;
  return static_cast<int>(std::distance(doc.lines.begin(), it) - 1);
}

int findActiveLyricLineIndex(const LrcDocument& doc, double timeSec) noexcept {
  const int idx = findLatestLyricLineIndex(doc, timeSec);
  if (idx < 0) return -1;
  const auto& line = doc.lines[static_cast<size_t>(idx)];
  return (timeSec >= line.startSec && timeSec < line.endSec) ? idx : -1;
}

double evaluateLyricLineProgress(const LyricLine& line, double timeSec) noexcept {
  if (timeSec <= line.startSec) return 0.0;
  if (timeSec >= line.endSec) return 1.0;

  if (!line.words.empty()) {
    size_t totalCp = 0;
    for (const auto& w : line.words) {
      totalCp += countUtf8Codepoints(w.text);
    }
    if (totalCp > 0) {
      size_t accumCp = 0;
      for (const auto& w : line.words) {
        const size_t wCp = countUtf8Codepoints(w.text);
        if (timeSec < w.startSec) {
          return static_cast<double>(accumCp) / static_cast<double>(totalCp);
        }
        if (timeSec < w.endSec && w.endSec > w.startSec + 1e-6) {
          const double wf = (timeSec - w.startSec) / (w.endSec - w.startSec);
          return std::clamp((static_cast<double>(accumCp) + wf * static_cast<double>(wCp)) /
                                static_cast<double>(totalCp),
                            0.0, 1.0);
        }
        accumCp += wCp;
      }
      return 1.0;
    }
  }

  const double dur = line.endSec - line.startSec;
  if (dur <= 1e-6) return 1.0;
  return std::clamp((timeSec - line.startSec) / dur, 0.0, 1.0);
}

void applyLyricPreset(PropertyBag& props, std::string_view presetName) {
  auto setSel = [&](std::string_view key, std::string_view val) {
    if (auto* p = props.find(key)) {
      p->value = std::string(val);
    }
  };
  auto setF = [&](std::string_view key, float val) {
    if (auto* p = props.find(key)) {
      p->value = val;
    }
  };
  auto setI = [&](std::string_view key, int val) {
    if (auto* p = props.find(key)) {
      p->value = val;
    }
  };

  setSel("lyricPreset", presetName);

  if (presetName == "AppleMusicFlow") {
    setSel("layoutMode", "AppleMusicScroll");
    setI("visibleLinesBefore", 2);
    setI("visibleLinesAfter", 3);
    setF("lineGapPx", 52.0f);
    setSel("enterStyle", "SlideUp");
    setSel("exitStyle", "Fade");
    setF("enterDurationSec", 0.42f);
    setF("exitDurationSec", 0.35f);
    setF("motionDistancePx", 22.0f);
    setSel("motionEasing", "Spring");
    setSel("highlightMode", "HdrGlow");
    setF("activeScale", 1.08f);
    setF("inactiveOpacity", 0.34f);
    setF("activeHdrGain", 1.35f);
    setF("letterSpacing", 0.8f);
  } else if (presetName == "KaraokeSweep") {
    setSel("layoutMode", "DualLine");
    setI("visibleLinesBefore", 0);
    setI("visibleLinesAfter", 1);
    setF("lineGapPx", 46.0f);
    setSel("enterStyle", "Fade");
    setSel("exitStyle", "Fade");
    setF("enterDurationSec", 0.25f);
    setF("exitDurationSec", 0.25f);
    setF("motionDistancePx", 12.0f);
    setSel("motionEasing", "EaseOut");
    setSel("highlightMode", "KaraokeSweep");
    setF("activeScale", 1.04f);
    setF("inactiveOpacity", 0.48f);
    setF("activeHdrGain", 1.45f);
    setF("letterSpacing", 1.0f);
  } else if (presetName == "KineticSlide") {
    setSel("layoutMode", "SingleLine");
    setI("visibleLinesBefore", 0);
    setI("visibleLinesAfter", 0);
    setSel("enterStyle", "SlideLeft");
    setSel("exitStyle", "SlideRight");
    setF("enterDurationSec", 0.34f);
    setF("exitDurationSec", 0.24f);
    setF("motionDistancePx", 64.0f);
    setSel("motionEasing", "Overshoot");
    setSel("highlightMode", "ColorShift");
    setF("activeScale", 1.06f);
    setF("inactiveOpacity", 0.0f);
    setF("activeHdrGain", 1.25f);
    setF("letterSpacing", 1.5f);
  } else if (presetName == "BlurDissolve") {
    setSel("layoutMode", "SingleLine");
    setI("visibleLinesBefore", 0);
    setI("visibleLinesAfter", 0);
    setSel("enterStyle", "ExpandTracking");
    setSel("exitStyle", "ExpandTracking");
    setF("enterDurationSec", 0.50f);
    setF("exitDurationSec", 0.45f);
    setF("motionDistancePx", 18.0f);
    setSel("motionEasing", "EaseInOut");
    setSel("highlightMode", "HdrGlow");
    setF("activeScale", 1.03f);
    setF("inactiveOpacity", 0.0f);
    setF("activeHdrGain", 1.30f);
    setF("letterSpacing", 2.4f);
  } else if (presetName == "Typewriter") {
    setSel("layoutMode", "SingleLine");
    setI("visibleLinesBefore", 0);
    setI("visibleLinesAfter", 0);
    setSel("enterStyle", "Typewriter");
    setSel("exitStyle", "Fade");
    setF("enterDurationSec", 0.65f);
    setF("exitDurationSec", 0.25f);
    setF("motionDistancePx", 0.0f);
    setSel("motionEasing", "EaseOut");
    setSel("highlightMode", "None");
    setSel("typewriterCursor", "Bar");
    setF("activeScale", 1.0f);
    setF("inactiveOpacity", 0.0f);
    setF("activeHdrGain", 1.15f);
    setF("letterSpacing", 1.6f);
  } else if (presetName == "WordPopBeat") {
    setSel("layoutMode", "SingleLine");
    setI("visibleLinesBefore", 0);
    setI("visibleLinesAfter", 0);
    setSel("enterStyle", "WordPop");
    setSel("exitStyle", "ScaleShrink");
    setF("enterDurationSec", 0.28f);
    setF("exitDurationSec", 0.22f);
    setF("motionDistancePx", 16.0f);
    setSel("motionEasing", "Overshoot");
    setSel("highlightMode", "WordPop");
    setF("activeScale", 1.10f);
    setF("inactiveOpacity", 0.35f);
    setF("activeHdrGain", 1.40f);
    setF("beatPulseAmount", 0.12f);
    setF("letterSpacing", 0.6f);
  } else if (presetName == "GlitchSnap") {
    setSel("layoutMode", "SingleLine");
    setI("visibleLinesBefore", 0);
    setI("visibleLinesAfter", 0);
    setSel("enterStyle", "GlitchSnap");
    setSel("exitStyle", "GlitchSnap");
    setF("enterDurationSec", 0.18f);
    setF("exitDurationSec", 0.16f);
    setF("motionDistancePx", 28.0f);
    setSel("motionEasing", "EaseOut");
    setSel("highlightMode", "HdrGlow");
    setF("activeScale", 1.05f);
    setF("inactiveOpacity", 0.0f);
    setF("activeHdrGain", 1.50f);
    setF("beatPulseAmount", 0.10f);
    setF("letterSpacing", 2.0f);
  } else {
    // Default: CinemaFade
    setSel("layoutMode", "SingleLine");
    setI("visibleLinesBefore", 0);
    setI("visibleLinesAfter", 0);
    setF("lineGapPx", 44.0f);
    setSel("enterStyle", "SlideUp");
    setSel("exitStyle", "SlideUp");
    setF("enterDurationSec", 0.36f);
    setF("exitDurationSec", 0.30f);
    setF("motionDistancePx", 16.0f);
    setSel("motionEasing", "EaseOut");
    setSel("highlightMode", "ColorShift");
    setF("activeScale", 1.02f);
    setF("inactiveOpacity", 0.35f);
    setF("activeHdrGain", 1.15f);
    setF("letterSpacing", 1.8f);
  }
}

}  // namespace iota::model
