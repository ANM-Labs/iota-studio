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

#include "iota/script/lua_engine.hpp"

#include "iota/core/types.hpp"
#include "iota/model/hierarchy_ops.hpp"
#include "iota/model/keyframes.hpp"
#include "iota/model/measured_var.hpp"
#include "iota/model/property.hpp"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

namespace iota::script {
namespace {

constexpr const char* kRegStateKey = "__iota_script_state";

struct RuntimeState {
  ScriptContext* ctx = nullptr;
  std::vector<ScriptLogEntry> logs;
  bool mutated = false;
  size_t executedInstructions = 0;
};

RuntimeState* getState(lua_State* L) {
  lua_getfield(L, LUA_REGISTRYINDEX, kRegStateKey);
  auto* state = static_cast<RuntimeState*>(lua_touserdata(L, -1));
  lua_pop(L, 1);
  if (!state || !state->ctx || !state->ctx->project) {
    luaL_error(L, "Iota script runtime has no active project");
  }
  return state;
}

void instructionHook(lua_State* L, lua_Debug* /*ar*/) {
  lua_getfield(L, LUA_REGISTRYINDEX, kRegStateKey);
  auto* state = static_cast<RuntimeState*>(lua_touserdata(L, -1));
  lua_pop(L, 1);
  if (!state || !state->ctx) return;
  state->executedInstructions += 5000;
  if (state->ctx->maxInstructions > 0 &&
      state->executedInstructions > state->ctx->maxInstructions) {
    luaL_error(L,
               "Script aborted: exceeded instruction budget (%I)",
               static_cast<lua_Integer>(state->ctx->maxInstructions));
  }
}

std::string formatLuaArgs(lua_State* L, int startIdx) {
  const int n = lua_gettop(L);
  std::string out;
  for (int i = startIdx; i <= n; ++i) {
    if (i > startIdx) out.push_back('\t');
    size_t len = 0;
    const char* s = luaL_tolstring(L, i, &len);
    if (s) out.append(s, len);
    lua_pop(L, 1);
  }
  return out;
}

int luaLogInfo(lua_State* L) {
  auto* st = getState(L);
  st->logs.push_back({ScriptLogEntry::Level::Info, formatLuaArgs(L, 1)});
  return 0;
}

int luaLogWarn(lua_State* L) {
  auto* st = getState(L);
  st->logs.push_back({ScriptLogEntry::Level::Warn, formatLuaArgs(L, 1)});
  return 0;
}

// --- Helpers for comp / layer indexing (1-based in Lua) ---

int resolveCompIndex0(lua_State* L, int argIdx, iota::model::Project& proj) {
  if (lua_isinteger(L, argIdx) || lua_isnumber(L, argIdx)) {
    const int idx1 = static_cast<int>(luaL_checkinteger(L, argIdx));
    const int idx0 = idx1 - 1;
    if (idx0 < 0 || idx0 >= static_cast<int>(proj.compositions.size())) {
      return -1;
    }
    return idx0;
  }
  if (lua_isstring(L, argIdx)) {
    const char* nameOrId = lua_tostring(L, argIdx);
    if (!nameOrId) return -1;
    const std::string_view sv(nameOrId);
    for (size_t i = 0; i < proj.compositions.size(); ++i) {
      if (proj.compositions[i].id == sv || proj.compositions[i].displayName == sv) {
        return static_cast<int>(i);
      }
    }
  }
  return -1;
}

iota::model::Composition& requireComp(lua_State* L, int compIdx0, RuntimeState* st) {
  auto& comps = st->ctx->project->compositions;
  if (compIdx0 < 0 || compIdx0 >= static_cast<int>(comps.size())) {
    luaL_error(L, "Invalid composition index %d", compIdx0 + 1);
  }
  return comps[static_cast<size_t>(compIdx0)];
}

iota::model::Element& requireLayer(lua_State* L, int compIdx0, int elemIdx0, RuntimeState* st) {
  auto& comp = requireComp(L, compIdx0, st);
  if (elemIdx0 < 0 || elemIdx0 >= static_cast<int>(comp.elements.size())) {
    luaL_error(L, "Invalid layer index %d in composition %d", elemIdx0 + 1, compIdx0 + 1);
  }
  return comp.elements[static_cast<size_t>(elemIdx0)];
}

std::pair<int, int> extractLayerCoords(lua_State* L, int selfIdx) {
  luaL_checktype(L, selfIdx, LUA_TTABLE);
  lua_getfield(L, selfIdx, "compIndex");
  const int compIdx0 = static_cast<int>(luaL_checkinteger(L, -1)) - 1;
  lua_pop(L, 1);
  lua_getfield(L, selfIdx, "index");
  const int elemIdx0 = static_cast<int>(luaL_checkinteger(L, -1)) - 1;
  lua_pop(L, 1);
  return {compIdx0, elemIdx0};
}

int extractCompCoord(lua_State* L, int selfIdx) {
  luaL_checktype(L, selfIdx, LUA_TTABLE);
  lua_getfield(L, selfIdx, "index");
  const int compIdx0 = static_cast<int>(luaL_checkinteger(L, -1)) - 1;
  lua_pop(L, 1);
  return compIdx0;
}

void pushLayerObject(lua_State* L, int compIdx0, int elemIdx0, const iota::model::Element& el);

// --- Layer methods ---

int luaLayerName(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const auto& el = requireLayer(L, ci, ei, st);
  const std::string name =
      el.displayName.empty() ? std::string(iota::model::elementTypeToString(el.type)) : el.displayName;
  lua_pushlstring(L, name.data(), name.size());
  return 1;
}

int luaLayerSetName(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const char* s = luaL_checkstring(L, 2);
  auto& el = requireLayer(L, ci, ei, st);
  el.displayName = s ? s : "";
  lua_pushstring(L, el.displayName.c_str());
  lua_setfield(L, 1, "name");
  st->mutated = true;
  return 0;
}

int luaLayerType(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const auto& el = requireLayer(L, ci, ei, st);
  const auto t = iota::model::elementTypeToString(el.type);
  lua_pushlstring(L, t.data(), t.size());
  return 1;
}

int luaLayerVisible(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const auto& el = requireLayer(L, ci, ei, st);
  lua_pushboolean(L, el.props.getBool("visible", true) ? 1 : 0);
  return 1;
}

int luaLayerSetVisible(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const bool vis = lua_toboolean(L, 2) != 0;
  auto& el = requireLayer(L, ci, ei, st);
  el.props.setBool("visible", vis);
  st->mutated = true;
  return 0;
}

int luaLayerInPoint(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const auto& el = requireLayer(L, ci, ei, st);
  lua_pushnumber(L, static_cast<lua_Number>(std::max(0.0f, el.props.getFloat("inPointSec", 0.0f))));
  return 1;
}

int luaLayerOutPoint(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const auto& el = requireLayer(L, ci, ei, st);
  lua_pushnumber(L, static_cast<lua_Number>(el.props.getFloat("outPointSec", -1.0f)));
  return 1;
}

int luaLayerSetInPoint(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const float val = std::clamp(static_cast<float>(luaL_checknumber(L, 2)), 0.0f, 3600.0f);
  auto& el = requireLayer(L, ci, ei, st);
  el.props.setFloat("inPointSec", val, 0.0f, 3600.0f, "9_timeline");
  st->mutated = true;
  return 0;
}

int luaLayerSetOutPoint(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const float val = std::clamp(static_cast<float>(luaL_checknumber(L, 2)), -1.0f, 3600.0f);
  auto& el = requireLayer(L, ci, ei, st);
  el.props.setFloat("outPointSec", val, -1.0f, 3600.0f, "9_timeline");
  st->mutated = true;
  return 0;
}

int luaLayerGet(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const char* key = luaL_checkstring(L, 2);
  const auto& el = requireLayer(L, ci, ei, st);
  const auto* entry = el.props.find(key);
  if (!entry) {
    lua_pushnil(L);
    return 1;
  }

  const auto parsed = iota::model::parseTypeTag(entry->typeTag);
  if (parsed.tag == iota::model::PropertyTypeTag::MVarFloat) {
    const auto mv = el.props.getMVar(key);
    lua_pushnumber(L, static_cast<lua_Number>(mv.slots.empty() ? 0.0f : mv.slots[0].a));
    return 1;
  }
  if (parsed.tag == iota::model::PropertyTypeTag::Vec2f) {
    const auto v = el.props.getVec2(key);
    lua_createtable(L, 0, 2);
    lua_pushnumber(L, v.x);
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, v.y);
    lua_setfield(L, -2, "y");
    return 1;
  }
  if (parsed.tag == iota::model::PropertyTypeTag::ColorRgba ||
      parsed.tag == iota::model::PropertyTypeTag::ColorRgb ||
      parsed.tag == iota::model::PropertyTypeTag::ColorRgbHl) {
    const auto c = el.props.getColorArgb(key);
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, c.r);
    lua_setfield(L, -2, "r");
    lua_pushinteger(L, c.g);
    lua_setfield(L, -2, "g");
    lua_pushinteger(L, c.b);
    lua_setfield(L, -2, "b");
    lua_pushinteger(L, c.a);
    lua_setfield(L, -2, "a");
    return 1;
  }

  if (std::holds_alternative<bool>(entry->value)) {
    lua_pushboolean(L, std::get<bool>(entry->value) ? 1 : 0);
  } else if (std::holds_alternative<int64_t>(entry->value)) {
    lua_pushinteger(L, static_cast<lua_Integer>(std::get<int64_t>(entry->value)));
  } else if (std::holds_alternative<double>(entry->value)) {
    lua_pushnumber(L, static_cast<lua_Number>(std::get<double>(entry->value)));
  } else if (std::holds_alternative<std::string>(entry->value)) {
    const auto& s = std::get<std::string>(entry->value);
    lua_pushlstring(L, s.data(), s.size());
  } else {
    lua_pushnil(L);
  }
  return 1;
}

int luaLayerSet(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const char* key = luaL_checkstring(L, 2);
  auto& el = requireLayer(L, ci, ei, st);
  const auto* existing = el.props.find(key);

  if (lua_isboolean(L, 3)) {
    const bool b = lua_toboolean(L, 3) != 0;
    el.props.setBool(key, b, existing ? existing->groupTag : "0_general");
  } else if (lua_isinteger(L, 3) &&
             existing &&
             std::holds_alternative<int64_t>(existing->value)) {
    const auto parsed = iota::model::parseTypeTag(existing->typeTag);
    const int lo = parsed.hasBounds ? static_cast<int>(std::lround(parsed.minVal)) : 0;
    const int hi = parsed.hasBounds ? static_cast<int>(std::lround(parsed.maxVal)) : 100;
    el.props.setInt(key, static_cast<int>(lua_tointeger(L, 3)), lo, hi, existing->groupTag);
  } else if (lua_isnumber(L, 3)) {
    const float f = static_cast<float>(lua_tonumber(L, 3));
    if (existing) {
      const auto parsed = iota::model::parseTypeTag(existing->typeTag);
      if (parsed.tag == iota::model::PropertyTypeTag::MVarFloat) {
        auto mv = el.props.getMVar(key);
        if (mv.slots.empty()) {
          mv = iota::model::MVariableFloat::constant(f);
        } else {
          mv.slots[0].a = f;
          mv.slots[0].b = f;
        }
        el.props.setMVar(key, mv, existing->typeTag, existing->groupTag);
      } else if (std::holds_alternative<int64_t>(existing->value)) {
        const int lo = parsed.hasBounds ? static_cast<int>(std::lround(parsed.minVal)) : 0;
        const int hi = parsed.hasBounds ? static_cast<int>(std::lround(parsed.maxVal)) : 100;
        el.props.setInt(key, static_cast<int>(std::llround(f)), lo, hi, existing->groupTag);
      } else {
        const float lo = parsed.hasBounds ? parsed.minVal : 0.0f;
        const float hi = parsed.hasBounds ? parsed.maxVal : 1.0f;
        el.props.setFloat(key, f, lo, hi, existing->groupTag);
      }
    } else {
      el.props.setFloat(key, f);
    }
  } else if (lua_isstring(L, 3)) {
    const char* s = lua_tostring(L, 3);
    const std::string tag = (existing && !existing->typeTag.empty()) ? existing->typeTag : "txt";
    const std::string grp = (existing && !existing->groupTag.empty()) ? existing->groupTag : "0_general";
    el.props.setString(key, s ? s : "", tag, grp);
    if (auto* updated = el.props.find(key); updated && tag.rfind("_child", 0) == 0) {
      iota::model::seedVariantChildren(*updated, key, s ? s : "");
    }
  } else {
    return luaL_error(L, "Unsupported value type for layer:set('%s', ...)", key);
  }
  st->mutated = true;
  return 0;
}

int luaLayerSetColor(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const char* key = luaL_checkstring(L, 2);
  auto toByte = [&](int idx, int def) -> uint8_t {
    if (lua_isnoneornil(L, idx)) return static_cast<uint8_t>(def);
    const double v = luaL_checknumber(L, idx);
    if (v >= 0.0 && v <= 1.0 && !lua_isinteger(L, idx)) {
      return static_cast<uint8_t>(std::clamp(std::lround(v * 255.0), 0L, 255L));
    }
    return static_cast<uint8_t>(std::clamp(std::lround(v), 0L, 255L));
  };
  iota::core::ColorRgba c;
  c.r = toByte(3, 255);
  c.g = toByte(4, 255);
  c.b = toByte(5, 255);
  c.a = toByte(6, 255);
  auto& el = requireLayer(L, ci, ei, st);
  const auto* existing = el.props.find(key);
  const std::string typeTag = (existing && !existing->typeTag.empty()) ? existing->typeTag : "crgba";
  const std::string grpTag = existing ? existing->groupTag : "1_appearance";
  el.props.setColorArgb(key, c, typeTag, grpTag);
  st->mutated = true;
  return 0;
}

int luaLayerSetVec2(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const char* key = luaL_checkstring(L, 2);
  const float x = static_cast<float>(luaL_checknumber(L, 3));
  const float y = static_cast<float>(luaL_checknumber(L, 4));
  auto& el = requireLayer(L, ci, ei, st);
  const auto* existing = el.props.find(key);
  float lo = 0.0f;
  float hi = 1.0f;
  if (existing) {
    const auto parsed = iota::model::parseTypeTag(existing->typeTag);
    if (parsed.hasBounds) {
      lo = parsed.minVal;
      hi = parsed.maxVal;
    }
  }
  el.props.setVec2(key, {x, y}, lo, hi, existing ? existing->groupTag : "0_general");
  st->mutated = true;
  return 0;
}

int luaLayerShaderCode(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const auto& el = requireLayer(L, ci, ei, st);
  std::string code = el.props.getString("shaderCode", "");
  if (code.empty()) code = el.props.getString("fragmentShader", "");
  if (code.empty()) {
    const std::string uri = el.props.getString("customShader", "");
    constexpr std::string_view kLocalPrefix = "local:";
    if (uri.rfind(kLocalPrefix, 0) == 0) {
      const std::string assetName = uri.substr(kLocalPrefix.size());
      auto it = st->ctx->project->localAssets.find(assetName);
      if (it != st->ctx->project->localAssets.end()) {
        code.assign(reinterpret_cast<const char*>(it->second.data()), it->second.size());
      }
    }
  }
  lua_pushlstring(L, code.data(), code.size());
  return 1;
}

int luaLayerSetShaderCode(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  size_t len = 0;
  const char* src = luaL_checklstring(L, 2, &len);
  auto& el = requireLayer(L, ci, ei, st);
  const std::string code(src, len);
  el.props.setString("shaderCode", code, "etxt", "2_shader");
  const std::string uri = el.props.getString("customShader", "");
  constexpr std::string_view kLocalPrefix = "local:";
  if (uri.rfind(kLocalPrefix, 0) == 0) {
    const std::string assetName = uri.substr(kLocalPrefix.size());
    std::vector<uint8_t> bytes(code.begin(), code.end());
    st->ctx->project->localAssets[assetName] = iota::model::SharedBytes(std::move(bytes));
  }
  st->mutated = true;
  return 0;
}

int luaLayerDuplicate(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  auto& comp = requireComp(L, ci, st);
  if (ei < 0 || ei >= static_cast<int>(comp.elements.size())) {
    return luaL_error(L, "Invalid layer index");
  }
  auto copy = comp.elements[static_cast<size_t>(ei)];
  if (!copy.displayName.empty()) copy.displayName += " Copy";
  iota::model::assignFreshElementId(*st->ctx->project, copy);
  const int newIdx = ei + 1;
  comp.elements.insert(comp.elements.begin() + newIdx, std::move(copy));
  for (auto& tr : st->ctx->project->desktopTracks) {
    if (tr.compositionIndex == ci && tr.elementIndex >= newIdx) {
      ++tr.elementIndex;
    }
  }
  st->mutated = true;
  pushLayerObject(L, ci, newIdx, comp.elements[static_cast<size_t>(newIdx)]);
  return 1;
}

int shiftEffectsVector(std::vector<iota::model::Element>& effects,
                       double threshold,
                       double delta) {
  int shifted = 0;
  for (auto& fx : effects) {
    if (fx.props.find("inPointSec") != nullptr) {
      const double v = static_cast<double>(fx.props.getFloat("inPointSec", 0.0f));
      if (v >= threshold - 1e-6) {
        const float nv = static_cast<float>(std::max(0.0, v + delta));
        fx.props.setFloat("inPointSec", nv, 0.0f, 3600.0f, "9_timeline");
        ++shifted;
      }
    }
    if (fx.props.find("outPointSec") != nullptr) {
      const double v = static_cast<double>(fx.props.getFloat("outPointSec", -1.0f));
      if (v >= 0.0 && v >= threshold - 1e-6) {
        const float nv = static_cast<float>(std::max(0.0, v + delta));
        fx.props.setFloat("outPointSec", nv, -1.0f, 3600.0f, "9_timeline");
        ++shifted;
      }
    }
  }
  return shifted;
}

int luaLayerEffectCount(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const auto& el = requireLayer(L, ci, ei, st);
  lua_pushinteger(L, static_cast<lua_Integer>(el.effects.size()));
  return 1;
}

int luaLayerShiftEffectTimings(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  const double threshold = static_cast<double>(luaL_checknumber(L, 2));
  const double delta = static_cast<double>(luaL_checknumber(L, 3));
  auto& el = requireLayer(L, ci, ei, st);
  const int shifted = shiftEffectsVector(el.effects, threshold, delta);
  if (shifted > 0) st->mutated = true;
  lua_pushinteger(L, shifted);
  return 1;
}

int luaLayerRemove(lua_State* L) {
  auto* st = getState(L);
  auto [ci, ei] = extractLayerCoords(L, 1);
  auto& comp = requireComp(L, ci, st);
  if (ei < 0 || ei >= static_cast<int>(comp.elements.size())) {
    return luaL_error(L, "Invalid layer index");
  }
  comp.elements.erase(comp.elements.begin() + ei);
  auto& tracks = st->ctx->project->desktopTracks;
  tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [&](const auto& tr) {
                 return tr.compositionIndex == ci && tr.elementIndex == ei;
               }),
               tracks.end());
  for (auto& tr : tracks) {
    if (tr.compositionIndex == ci && tr.elementIndex > ei) {
      --tr.elementIndex;
    }
  }
  st->mutated = true;
  return 0;
}

void pushLayerObject(lua_State* L, int compIdx0, int elemIdx0, const iota::model::Element& el) {
  lua_createtable(L, 0, 18);
  lua_pushinteger(L, compIdx0 + 1);
  lua_setfield(L, -2, "compIndex");
  lua_pushinteger(L, elemIdx0 + 1);
  lua_setfield(L, -2, "index");
  const std::string name =
      el.displayName.empty() ? std::string(iota::model::elementTypeToString(el.type)) : el.displayName;
  lua_pushlstring(L, name.data(), name.size());
  lua_setfield(L, -2, "name");
  const auto t = iota::model::elementTypeToString(el.type);
  lua_pushlstring(L, t.data(), t.size());
  lua_setfield(L, -2, "type");

  struct Method { const char* name; lua_CFunction fn; };
  static constexpr Method kMethods[] = {
      {"getName", luaLayerName},
      {"setName", luaLayerSetName},
      {"getType", luaLayerType},
      {"visible", luaLayerVisible},
      {"setVisible", luaLayerSetVisible},
      {"inPoint", luaLayerInPoint},
      {"outPoint", luaLayerOutPoint},
      {"setInPoint", luaLayerSetInPoint},
      {"setOutPoint", luaLayerSetOutPoint},
      {"get", luaLayerGet},
      {"set", luaLayerSet},
      {"setColor", luaLayerSetColor},
      {"setVec2", luaLayerSetVec2},
      {"shaderCode", luaLayerShaderCode},
      {"setShaderCode", luaLayerSetShaderCode},
      {"duplicate", luaLayerDuplicate},
      {"remove", luaLayerRemove},
      {"effectCount", luaLayerEffectCount},
      {"shiftEffectTimings", luaLayerShiftEffectTimings},
  };
  for (const auto& m : kMethods) {
    lua_pushcfunction(L, m.fn);
    lua_setfield(L, -2, m.name);
  }
}

// --- Comp methods ---

int luaCompLayerCount(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const auto& comp = requireComp(L, ci, st);
  lua_pushinteger(L, static_cast<lua_Integer>(comp.elements.size()));
  return 1;
}

int luaCompLayers(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const auto& comp = requireComp(L, ci, st);
  lua_createtable(L, static_cast<int>(comp.elements.size()), 0);
  for (size_t i = 0; i < comp.elements.size(); ++i) {
    pushLayerObject(L, ci, static_cast<int>(i), comp.elements[i]);
    lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
  }
  return 1;
}

int luaCompFindLayer(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const char* query = luaL_checkstring(L, 2);
  const auto& comp = requireComp(L, ci, st);
  const std::string_view q(query ? query : "");
  for (size_t i = 0; i < comp.elements.size(); ++i) {
    const auto& el = comp.elements[i];
    const auto typeName = iota::model::elementTypeToString(el.type);
    if (el.displayName == q || typeName == q) {
      pushLayerObject(L, ci, static_cast<int>(i), el);
      return 1;
    }
  }
  lua_pushnil(L);
  return 1;
}

int luaCompAddLayer(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const char* typeStr = luaL_checkstring(L, 2);
  const auto elType = iota::model::elementTypeFromString(typeStr ? typeStr : "");
  if (elType == iota::model::ElementType::Unknown) {
    return luaL_error(L, "Unknown layer type '%s'", typeStr ? typeStr : "");
  }
  auto& comp = requireComp(L, ci, st);
  auto el = iota::model::createDefaultElement(elType);
  iota::model::assignFreshElementId(*st->ctx->project, el);
  comp.elements.push_back(std::move(el));
  const int newIdx = static_cast<int>(comp.elements.size()) - 1;
  st->mutated = true;
  pushLayerObject(L, ci, newIdx, comp.elements.back());
  return 1;
}

int luaCompStartOffset(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const auto& comp = requireComp(L, ci, st);
  lua_pushnumber(L, static_cast<lua_Number>(comp.props.getFloat("startOffsetSec", 0.0f)));
  return 1;
}

int luaCompSetStartOffset(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const float val = std::clamp(static_cast<float>(luaL_checknumber(L, 2)), 0.0f, 36000.0f);
  auto& comp = requireComp(L, ci, st);
  comp.props.setFloat("startOffsetSec", val, 0.0f, 36000.0f, "9_timeline");
  st->mutated = true;
  return 0;
}

int luaCompEffectCount(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const auto& comp = requireComp(L, ci, st);
  lua_pushinteger(L, static_cast<lua_Integer>(comp.effects.size()));
  return 1;
}

int luaCompShiftEffectTimings(lua_State* L) {
  auto* st = getState(L);
  const int ci = extractCompCoord(L, 1);
  const double threshold = static_cast<double>(luaL_checknumber(L, 2));
  const double delta = static_cast<double>(luaL_checknumber(L, 3));
  auto& comp = requireComp(L, ci, st);
  const int shifted = shiftEffectsVector(comp.effects, threshold, delta);
  if (shifted > 0) st->mutated = true;
  lua_pushinteger(L, shifted);
  return 1;
}

void pushCompObject(lua_State* L, int compIdx0, const iota::model::Project& proj) {
  const auto& comp = proj.compositions[static_cast<size_t>(compIdx0)];
  lua_createtable(L, 0, 14);
  lua_pushinteger(L, compIdx0 + 1);
  lua_setfield(L, -2, "index");
  lua_pushlstring(L, comp.id.data(), comp.id.size());
  lua_setfield(L, -2, "id");
  lua_pushlstring(L, comp.displayName.data(), comp.displayName.size());
  lua_setfield(L, -2, "name");
  lua_pushinteger(L, iota::model::effectiveCompositionWidth(proj, compIdx0));
  lua_setfield(L, -2, "width");
  lua_pushinteger(L, iota::model::effectiveCompositionHeight(proj, compIdx0));
  lua_setfield(L, -2, "height");
  lua_pushinteger(L, iota::model::effectiveCompositionFps(proj, compIdx0));
  lua_setfield(L, -2, "fps");

  lua_pushcfunction(L, luaCompLayerCount);
  lua_setfield(L, -2, "layerCount");
  lua_pushcfunction(L, luaCompLayers);
  lua_setfield(L, -2, "layers");
  lua_pushcfunction(L, luaCompFindLayer);
  lua_setfield(L, -2, "findLayer");
  lua_pushcfunction(L, luaCompAddLayer);
  lua_setfield(L, -2, "addLayer");
  lua_pushcfunction(L, luaCompStartOffset);
  lua_setfield(L, -2, "startOffset");
  lua_pushcfunction(L, luaCompSetStartOffset);
  lua_setfield(L, -2, "setStartOffset");
  lua_pushcfunction(L, luaCompEffectCount);
  lua_setfield(L, -2, "effectCount");
  lua_pushcfunction(L, luaCompShiftEffectTimings);
  lua_setfield(L, -2, "shiftEffectTimings");
}

// --- `audio` table ---

int luaAudioDuration(lua_State* L) {
  auto* st = getState(L);
  lua_pushnumber(L, static_cast<lua_Number>(std::max(0.0, st->ctx->audioDurationSec)));
  return 1;
}

int luaAudioTime(lua_State* L) {
  auto* st = getState(L);
  lua_pushnumber(L, static_cast<lua_Number>(std::max(0.0, st->ctx->playheadTimeSec)));
  return 1;
}

int luaAudioSampleRate(lua_State* L) {
  auto* st = getState(L);
  lua_pushinteger(L, st->ctx->audioSampleRate);
  return 1;
}

int luaAudioChannels(lua_State* L) {
  auto* st = getState(L);
  lua_pushinteger(L, st->ctx->audioChannels);
  return 1;
}

int luaAudioTitle(lua_State* L) {
  auto* st = getState(L);
  lua_pushlstring(L, st->ctx->audioTitle.data(), st->ctx->audioTitle.size());
  return 1;
}

// --- `project` table ---

int luaProjectName(lua_State* L) {
  auto* st = getState(L);
  const auto& n = st->ctx->project->metadata.name;
  lua_pushlstring(L, n.data(), n.size());
  return 1;
}

int luaProjectSetName(lua_State* L) {
  auto* st = getState(L);
  const char* s = luaL_checkstring(L, 1);
  st->ctx->project->metadata.name = s ? s : "Untitled Project";
  st->mutated = true;
  return 0;
}

int luaProjectWorkArea(lua_State* L) {
  auto* st = getState(L);
  const auto& meta = st->ctx->project->metadata;
  const double start = std::max(0.0, meta.workAreaStartSec);
  const double end = meta.workAreaEndSec >= 0.0
                         ? meta.workAreaEndSec
                         : std::max(start, st->ctx->audioDurationSec);
  lua_pushnumber(L, static_cast<lua_Number>(start));
  lua_pushnumber(L, static_cast<lua_Number>(end));
  lua_pushboolean(L, meta.workAreaLoop ? 1 : 0);
  lua_pushboolean(L, meta.workAreaEndSec >= 0.0 ? 1 : 0);
  return 4;
}

int luaProjectSetWorkArea(lua_State* L) {
  auto* st = getState(L);
  const double start = std::max(0.0, static_cast<double>(luaL_checknumber(L, 1)));
  const double end = std::max(start, static_cast<double>(luaL_checknumber(L, 2)));
  auto& meta = st->ctx->project->metadata;
  meta.workAreaStartSec = start;
  meta.workAreaEndSec = end;
  if (!lua_isnoneornil(L, 3)) {
    meta.workAreaLoop = lua_toboolean(L, 3) != 0;
  }
  st->mutated = true;
  return 0;
}

int luaProjectMarkers(lua_State* L) {
  auto* st = getState(L);
  const auto& markers = st->ctx->project->metadata.markers;
  lua_createtable(L, static_cast<int>(markers.size()), 0);
  for (size_t i = 0; i < markers.size(); ++i) {
    const auto& m = markers[i];
    lua_createtable(L, 0, 3);
    lua_pushnumber(L, static_cast<lua_Number>(m.timeSec));
    lua_setfield(L, -2, "time");
    lua_pushlstring(L, m.label.data(), m.label.size());
    lua_setfield(L, -2, "label");
    lua_pushinteger(L, m.colorIndex);
    lua_setfield(L, -2, "colorIndex");
    lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
  }
  return 1;
}

int luaProjectAddMarker(lua_State* L) {
  auto* st = getState(L);
  const double t = std::max(0.0, static_cast<double>(luaL_checknumber(L, 1)));
  const char* label = luaL_optstring(L, 2, "Marker");
  const int colorIdx = static_cast<int>(luaL_optinteger(L, 3, 0));
  auto& markers = st->ctx->project->metadata.markers;
  markers.push_back({t, label ? label : "Marker", std::clamp(colorIdx, 0, 4)});
  std::sort(markers.begin(), markers.end(), [](const auto& a, const auto& b) {
    return a.timeSec < b.timeSec;
  });
  st->mutated = true;
  return 0;
}

int luaProjectShiftMarkers(lua_State* L) {
  auto* st = getState(L);
  const double fromTime = static_cast<double>(luaL_checknumber(L, 1));
  const double delta = static_cast<double>(luaL_checknumber(L, 2));
  int shifted = 0;
  for (auto& m : st->ctx->project->metadata.markers) {
    if (m.timeSec >= fromTime - 1e-6) {
      m.timeSec = std::max(0.0, m.timeSec + delta);
      ++shifted;
    }
  }
  if (shifted > 0) {
    std::sort(st->ctx->project->metadata.markers.begin(),
              st->ctx->project->metadata.markers.end(),
              [](const auto& a, const auto& b) { return a.timeSec < b.timeSec; });
    st->mutated = true;
  }
  lua_pushinteger(L, shifted);
  return 1;
}

int luaProjectClearMarkers(lua_State* L) {
  auto* st = getState(L);
  if (!st->ctx->project->metadata.markers.empty()) {
    st->ctx->project->metadata.markers.clear();
    st->mutated = true;
  }
  return 0;
}

int luaProjectCompCount(lua_State* L) {
  auto* st = getState(L);
  lua_pushinteger(L, static_cast<lua_Integer>(st->ctx->project->compositions.size()));
  return 1;
}

int luaProjectMainCompIndex(lua_State* L) {
  auto* st = getState(L);
  const int idx0 = iota::model::resolveMainCompositionIndex(*st->ctx->project);
  lua_pushinteger(L, idx0 + 1);
  return 1;
}

int luaProjectActiveCompIndex(lua_State* L) {
  auto* st = getState(L);
  const int maxIdx = static_cast<int>(st->ctx->project->compositions.size()) - 1;
  const int idx0 = std::clamp(st->ctx->activeCompIndex, 0, std::max(0, maxIdx));
  lua_pushinteger(L, idx0 + 1);
  return 1;
}

int luaProjectComp(lua_State* L) {
  auto* st = getState(L);
  auto& proj = *st->ctx->project;
  int idx0 = -1;
  if (lua_isnoneornil(L, 1)) {
    idx0 = std::clamp(st->ctx->activeCompIndex,
                      0,
                      std::max(0, static_cast<int>(proj.compositions.size()) - 1));
  } else {
    idx0 = resolveCompIndex0(L, 1, proj);
  }
  if (idx0 < 0 || idx0 >= static_cast<int>(proj.compositions.size())) {
    lua_pushnil(L);
    return 1;
  }
  pushCompObject(L, idx0, proj);
  return 1;
}

// --- `keyframes` table ---

int luaKfTrackCount(lua_State* L) {
  auto* st = getState(L);
  lua_pushinteger(L, static_cast<lua_Integer>(st->ctx->project->desktopTracks.size()));
  return 1;
}

int luaKfTracks(lua_State* L) {
  auto* st = getState(L);
  const auto& tracks = st->ctx->project->desktopTracks;
  lua_createtable(L, static_cast<int>(tracks.size()), 0);
  for (size_t i = 0; i < tracks.size(); ++i) {
    const auto& tr = tracks[i];
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, tr.compositionIndex + 1);
    lua_setfield(L, -2, "compIndex");
    lua_pushinteger(L, tr.elementIndex >= 0 ? tr.elementIndex + 1 : 0);
    lua_setfield(L, -2, "layerIndex");
    lua_pushlstring(L, tr.propertyPath.data(), tr.propertyPath.size());
    lua_setfield(L, -2, "property");
    lua_pushinteger(L, static_cast<lua_Integer>(tr.keyframes.size()));
    lua_setfield(L, -2, "keyCount");
    lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
  }
  return 1;
}

int luaKfMaxTime(lua_State* L) {
  auto* st = getState(L);
  const int filterComp0 = lua_isnoneornil(L, 1) ? -1 : static_cast<int>(luaL_checkinteger(L, 1)) - 1;
  double maxT = 0.0;
  for (const auto& tr : st->ctx->project->desktopTracks) {
    if (filterComp0 >= 0 && tr.compositionIndex != filterComp0) continue;
    for (const auto& kf : tr.keyframes) {
      if (kf.timeSec > maxT) {
        maxT = kf.timeSec;
      }
    }
  }
  lua_pushnumber(L, static_cast<lua_Number>(maxT));
  return 1;
}

int luaKfCheckShiftOverlap(lua_State* L) {
  auto* st = getState(L);
  const double fromTime = static_cast<double>(luaL_checknumber(L, 1));
  const double delta = static_cast<double>(luaL_checknumber(L, 2));
  const int filterComp0 = lua_isnoneornil(L, 3) ? -1 : static_cast<int>(luaL_checkinteger(L, 3)) - 1;

  lua_newtable(L);
  int outIdx = 1;
  for (const auto& tr : st->ctx->project->desktopTracks) {
    if (filterComp0 >= 0 && tr.compositionIndex != filterComp0) continue;
    double maxStatic = -1.0;
    for (const auto& kf : tr.keyframes) {
      if (kf.timeSec < fromTime - 1e-6 && kf.timeSec > maxStatic) {
        maxStatic = kf.timeSec;
      }
    }
    if (maxStatic < 0.0) continue;
    for (const auto& kf : tr.keyframes) {
      if (kf.timeSec >= fromTime - 1e-6) {
        const double newT = std::max(0.0, kf.timeSec + delta);
        if (newT <= maxStatic) {
          lua_createtable(L, 0, 5);
          lua_pushinteger(L, tr.compositionIndex + 1);
          lua_setfield(L, -2, "compIndex");
          lua_pushinteger(L, tr.elementIndex >= 0 ? tr.elementIndex + 1 : 0);
          lua_setfield(L, -2, "layerIndex");
          lua_pushlstring(L, tr.propertyPath.data(), tr.propertyPath.size());
          lua_setfield(L, -2, "property");
          lua_pushnumber(L, static_cast<lua_Number>(maxStatic));
          lua_setfield(L, -2, "maxStatic");
          lua_pushnumber(L, static_cast<lua_Number>(newT));
          lua_setfield(L, -2, "newTime");
          lua_rawseti(L, -2, outIdx++);
        }
      }
    }
  }
  return 1;
}

int luaKfShift(lua_State* L) {
  auto* st = getState(L);
  const double fromTime = static_cast<double>(luaL_checknumber(L, 1));
  const double delta = static_cast<double>(luaL_checknumber(L, 2));
  const int filterComp0 = lua_isnoneornil(L, 3) ? -1 : static_cast<int>(luaL_checkinteger(L, 3)) - 1;

  int shifted = 0;
  for (auto& tr : st->ctx->project->desktopTracks) {
    if (filterComp0 >= 0 && tr.compositionIndex != filterComp0) continue;
    bool trackChanged = false;
    for (auto& kf : tr.keyframes) {
      if (kf.timeSec >= fromTime - 1e-6) {
        kf.timeSec = std::max(0.0, kf.timeSec + delta);
        ++shifted;
        trackChanged = true;
      }
    }
    if (trackChanged) {
      std::sort(tr.keyframes.begin(), tr.keyframes.end(), [](const auto& a, const auto& b) {
        return a.timeSec < b.timeSec;
      });
      iota::model::recomputeAutoTangents(tr);
    }
  }
  if (shifted > 0) st->mutated = true;
  lua_pushinteger(L, shifted);
  return 1;
}

int luaKfScale(lua_State* L) {
  auto* st = getState(L);
  const double startT = static_cast<double>(luaL_checknumber(L, 1));
  const double endT = static_cast<double>(luaL_checknumber(L, 2));
  const double newEndT = std::max(startT, static_cast<double>(luaL_checknumber(L, 3)));
  const int filterComp0 = lua_isnoneornil(L, 4) ? -1 : static_cast<int>(luaL_checkinteger(L, 4)) - 1;
  const double oldSpan = endT - startT;
  if (oldSpan <= 1e-6) {
    lua_pushinteger(L, 0);
    return 1;
  }
  const double newSpan = newEndT - startT;
  int scaled = 0;
  for (auto& tr : st->ctx->project->desktopTracks) {
    if (filterComp0 >= 0 && tr.compositionIndex != filterComp0) continue;
    bool trackChanged = false;
    for (auto& kf : tr.keyframes) {
      if (kf.timeSec >= startT - 1e-6 && kf.timeSec <= endT + 1e-6) {
        const double u = (kf.timeSec - startT) / oldSpan;
        kf.timeSec = std::max(0.0, startT + u * newSpan);
        ++scaled;
        trackChanged = true;
      }
    }
    if (trackChanged) {
      std::sort(tr.keyframes.begin(), tr.keyframes.end(), [](const auto& a, const auto& b) {
        return a.timeSec < b.timeSec;
      });
      iota::model::recomputeAutoTangents(tr);
    }
  }
  if (scaled > 0) st->mutated = true;
  lua_pushinteger(L, scaled);
  return 1;
}

int luaKfSet(lua_State* L) {
  auto* st = getState(L);
  const int compIdx0 = static_cast<int>(luaL_checkinteger(L, 1)) - 1;
  const int elemIdx0 = static_cast<int>(luaL_checkinteger(L, 2)) - 1;
  const char* propPath = luaL_checkstring(L, 3);
  const double timeSec = std::max(0.0, static_cast<double>(luaL_checknumber(L, 4)));
  const char* easingStr = luaL_optstring(L, 6, "Linear");

  const auto& el = requireLayer(L, compIdx0, elemIdx0, st);
  const auto inferredType = iota::model::inferKeyframeValueType(el.props, propPath);

  iota::model::Keyframe kf;
  kf.timeSec = timeSec;
  kf.easing = iota::model::keyframeEasingFromString(easingStr ? easingStr : "Linear");
  if (lua_isboolean(L, 5)) {
    kf.value = (lua_toboolean(L, 5) != 0);
  } else if (lua_isnumber(L, 5)) {
    if (inferredType == iota::model::KeyframeValueType::Int) {
      kf.value = static_cast<int64_t>(lua_tointeger(L, 5));
    } else {
      kf.value = static_cast<float>(lua_tonumber(L, 5));
    }
  } else if (lua_isstring(L, 5)) {
    kf.value = std::string(lua_tostring(L, 5));
  } else {
    return luaL_error(L, "Unsupported keyframe value type");
  }

  iota::model::upsertKeyframe(
      st->ctx->project->desktopTracks, compIdx0, elemIdx0, propPath, inferredType, kf);
  st->mutated = true;
  return 0;
}

int luaKfClear(lua_State* L) {
  auto* st = getState(L);
  const int compIdx0 = static_cast<int>(luaL_checkinteger(L, 1)) - 1;
  const int elemIdx0 = static_cast<int>(luaL_checkinteger(L, 2)) - 1;
  const char* propPath = luaL_checkstring(L, 3);
  const bool removed = iota::model::removeKeyframeTrack(
      st->ctx->project->desktopTracks, compIdx0, elemIdx0, propPath);
  if (removed) st->mutated = true;
  lua_pushboolean(L, removed ? 1 : 0);
  return 1;
}

void registerLibTable(lua_State* L, const char* name, const luaL_Reg* funcs) {
  lua_newtable(L);
  luaL_setfuncs(L, funcs, 0);
  lua_setglobal(L, name);
}

void openSandboxedLibs(lua_State* L) {
  static constexpr luaL_Reg kLibs[] = {
      {LUA_GNAME, luaopen_base},
      {LUA_MATHLIBNAME, luaopen_math},
      {LUA_STRLIBNAME, luaopen_string},
      {LUA_TABLIBNAME, luaopen_table},
      {LUA_UTF8LIBNAME, luaopen_utf8},
  };
  for (const auto& lib : kLibs) {
    luaL_requiref(L, lib.name, lib.func, 1);
    lua_pop(L, 1);
  }
  // Strip file-loading / dynamic-code functions from _G.
  lua_pushnil(L);
  lua_setglobal(L, "dofile");
  lua_pushnil(L);
  lua_setglobal(L, "loadfile");
  lua_pushnil(L);
  lua_setglobal(L, "load");
}

}  // namespace

ScriptRunResult runScript(std::string_view code,
                          ScriptContext& ctx,
                          std::string_view chunkName) {
  ScriptRunResult result;
  if (!ctx.project) {
    result.error = "No active project in ScriptContext.";
    return result;
  }

  const auto t0 = std::chrono::steady_clock::now();
  iota::model::Project backup = *ctx.project;

  lua_State* L = luaL_newstate();
  if (!L) {
    result.error = "Failed to allocate Lua 5.4 state.";
    return result;
  }

  RuntimeState state;
  state.ctx = &ctx;

  lua_pushlightuserdata(L, &state);
  lua_setfield(L, LUA_REGISTRYINDEX, kRegStateKey);

  openSandboxedLibs(L);

  lua_pushcfunction(L, luaLogInfo);
  lua_setglobal(L, "log");
  lua_pushcfunction(L, luaLogInfo);
  lua_setglobal(L, "print");
  lua_pushcfunction(L, luaLogWarn);
  lua_setglobal(L, "warn");

  static constexpr luaL_Reg kAudioFuncs[] = {
      {"duration", luaAudioDuration},
      {"time", luaAudioTime},
      {"sampleRate", luaAudioSampleRate},
      {"channels", luaAudioChannels},
      {"title", luaAudioTitle},
      {nullptr, nullptr},
  };
  registerLibTable(L, "audio", kAudioFuncs);

  static constexpr luaL_Reg kProjectFuncs[] = {
      {"name", luaProjectName},
      {"setName", luaProjectSetName},
      {"workArea", luaProjectWorkArea},
      {"setWorkArea", luaProjectSetWorkArea},
      {"markers", luaProjectMarkers},
      {"addMarker", luaProjectAddMarker},
      {"shiftMarkers", luaProjectShiftMarkers},
      {"clearMarkers", luaProjectClearMarkers},
      {"compCount", luaProjectCompCount},
      {"mainCompIndex", luaProjectMainCompIndex},
      {"activeCompIndex", luaProjectActiveCompIndex},
      {"comp", luaProjectComp},
      {nullptr, nullptr},
  };
  registerLibTable(L, "project", kProjectFuncs);

  static constexpr luaL_Reg kKeyframeFuncs[] = {
      {"trackCount", luaKfTrackCount},
      {"tracks", luaKfTracks},
      {"maxTime", luaKfMaxTime},
      {"checkShiftOverlap", luaKfCheckShiftOverlap},
      {"shift", luaKfShift},
      {"scale", luaKfScale},
      {"set", luaKfSet},
      {"clear", luaKfClear},
      {nullptr, nullptr},
  };
  registerLibTable(L, "keyframes", kKeyframeFuncs);

  if (ctx.maxInstructions > 0) {
    lua_sethook(L, instructionHook, LUA_MASKCOUNT, 5000);
  }

  const std::string chunkStr(chunkName.empty() ? "script.lua" : chunkName);
  int status = luaL_loadbuffer(L, code.data(), code.size(), chunkStr.c_str());
  if (status == LUA_OK) {
    status = lua_pcall(L, 0, 0, 0);
  }

  if (status != LUA_OK) {
    const char* errMsg = lua_tostring(L, -1);
    result.error = errMsg ? errMsg : "Unknown Lua error";
    state.logs.push_back({ScriptLogEntry::Level::Error, result.error});
    *ctx.project = std::move(backup);
    result.ok = false;
    result.mutated = false;
  } else {
    result.ok = true;
    result.mutated = state.mutated;
  }

  lua_close(L);

  const auto t1 = std::chrono::steady_clock::now();
  result.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
  result.logs = std::move(state.logs);
  return result;
}

const std::vector<StarterScript>& bundledStarterScripts() {
  static const std::vector<StarterScript> kStarters = {
      {
          "retime_outro.lua",
          "Retime Outro to Audio",
          "Shifts outro keyframes, markers, work area, and clip/effect trims to match the loaded song duration.",
          R"lua(-- Retime Outro to Audio Duration (mirrors scripts/retime_outro.py)
-- Shifts outro keyframes, markers, clip trims (in/out points, comp start offsets,
-- and inline effect trims), and explicit work area bounds to match audio.duration().

local outro_window = 15.0        -- seconds before old end considered outro
local tail_sec = 0.1             -- subtracted from max keyframe when anchoring without explicit work area
local old_duration_override = nil -- set to a number (seconds) to override auto-detection
local force = false              -- set true to shift even if outro keys collide with earlier keys

local new_end = audio.duration()
if new_end <= 0.1 then
  warn("No audio track loaded (duration <= 0.1s). Aborting.")
  return
end

local wa_start, wa_end, wa_loop, wa_explicit = project.workArea()
local max_kf = keyframes.maxTime()

local old_duration = nil
local old_source = ""
if type(old_duration_override) == "number" and old_duration_override > 0 then
  old_duration = old_duration_override
  old_source = "old_duration_override"
elseif wa_explicit and math.abs(wa_end - new_end) >= 0.05 and (max_kf <= 0 or math.abs(max_kf - wa_end) <= 5.0) then
  old_duration = wa_end
  old_source = "work area end"
elseif max_kf > 0 then
  old_duration = math.max(0.001, max_kf - tail_sec)
  old_source = string.format("max keyframe (%.3fs - %.2fs tail)", max_kf, tail_sec)
elseif wa_explicit and wa_end > 0 then
  old_duration = wa_end
  old_source = "work area end"
else
  warn("Could not detect previous duration (no keyframes and no explicit work area). Set old_duration_override.")
  return
end

local delta = new_end - old_duration
if math.abs(delta) < 0.01 then
  log(string.format("Outro already aligned to %.2fs (source: %s).", new_end, old_source))
  return
end

local threshold = math.max(0.0, old_duration - outro_window)

if not force then
  local overlaps = keyframes.checkShiftOverlap(threshold, delta)
  if #overlaps > 0 then
    warn(string.format("Aborting: %d outro keyframe(s) would collide with earlier keyframes (set force = true to allow):", #overlaps))
    for _, ov in ipairs(overlaps) do
      warn(string.format("  Comp %d layer %d (%s): shifted %.3fs <= static %.3fs",
        ov.compIndex, ov.layerIndex, ov.property, ov.newTime, ov.maxStatic))
    end
    return
  end
end

local shifted_kf = keyframes.shift(threshold, delta)
local shifted_mk = project.shiftMarkers(threshold, delta)

local shifted_clips = 0
local shifted_fx = 0
for ci = 1, project.compCount() do
  local comp = project.comp(ci)
  local start_off = comp:startOffset()
  if start_off >= threshold - 1e-6 then
    comp:setStartOffset(math.max(0.0, start_off + delta))
    shifted_clips = shifted_clips + 1
  end
  shifted_fx = shifted_fx + comp:shiftEffectTimings(threshold, delta)

  for _, layer in ipairs(comp:layers()) do
    local in_pt = layer:inPoint()
    if in_pt >= threshold - 1e-6 then
      layer:setInPoint(math.max(0.0, in_pt + delta))
      shifted_clips = shifted_clips + 1
    end
    local out_pt = layer:outPoint()
    if out_pt >= 0 and out_pt >= threshold - 1e-6 then
      layer:setOutPoint(math.max(0.0, out_pt + delta))
      shifted_clips = shifted_clips + 1
    end
    shifted_fx = shifted_fx + layer:shiftEffectTimings(threshold, delta)
  end
end

if wa_explicit then
  local new_wa_start = wa_start
  local new_wa_end = wa_end
  local wa_changed = false
  if wa_start >= threshold - 1e-6 then
    new_wa_start = math.max(0.0, wa_start + delta)
    wa_changed = true
  end
  if wa_end >= threshold - 1e-6 then
    new_wa_end = math.max(0.0, wa_end + delta)
    wa_changed = true
  end
  if wa_changed then
    project.setWorkArea(new_wa_start, math.max(new_wa_start, new_wa_end), wa_loop)
  end
end

log(string.format(
  "Retimed outro from %.2fs (%s) -> %.2fs (delta %+.2fs, outro >= %.2fs): %d keyframes, %d markers, %d clip trims, %d effect trims.",
  old_duration, old_source, new_end, delta, threshold, shifted_kf, shifted_mk, shifted_clips, shifted_fx
))
)lua",
      },
      {
          "fit_to_audio.lua",
          "Fit Work Area to Audio",
          "Sets the work area end to audio.duration() and extends layers trimmed near the old end.",
          R"lua(-- Fit Work Area & Full-Track Layers to Audio Duration
local dur = audio.duration()
if dur <= 0.1 then
  warn("No audio track loaded.")
  return
end

local wa_start, wa_end, wa_loop = project.workArea()
project.setWorkArea(0.0, dur, wa_loop)

local updated = 0
for ci = 1, project.compCount() do
  local comp = project.comp(ci)
  for _, layer in ipairs(comp:layers()) do
    local out_pt = layer:outPoint()
    if out_pt > 0 and math.abs(out_pt - wa_end) < 0.25 then
      layer:setOutPoint(dur)
      updated = updated + 1
    end
  end
end

log(string.format("Work area set to 0.00s .. %.2fs (%d layers updated).", dur, updated))
)lua",
      },
      {
          "markers_from_bpm.lua",
          "Generate BPM Markers",
          "Clears or adds timeline markers every N bars across the audio duration.",
          R"lua(-- Generate Timeline Markers from BPM
local bpm = 128.0
local beats_per_bar = 4
local bars_per_marker = 4
local offset_sec = 0.0
local clear_existing = false

local dur = audio.duration()
if dur <= 0.1 then dur = 30.0 end

if clear_existing then
  project.clearMarkers()
end

local step_sec = (60.0 / bpm) * beats_per_bar * bars_per_marker
local count = 0
local t = offset_sec
local bar = 1

while t <= dur + 1e-4 do
  project.addMarker(t, string.format("Bar %d", bar), count % 5)
  t = t + step_sec
  bar = bar + bars_per_marker
  count = count + 1
end

log(string.format("Added %d markers at %.1f BPM (every %d bars = %.2fs).", count, bpm, bars_per_marker, step_sec))
)lua",
      },
      {
          "shift_after_playhead.lua",
          "Shift After Playhead",
          "Shifts all keyframes and markers at or after the current playhead by a signed offset.",
          R"lua(-- Shift Keyframes & Markers After Playhead
local delta_sec = 2.0  -- positive = push later, negative = pull earlier
local t0 = audio.time()

local kf_count = keyframes.shift(t0, delta_sec)
local mk_count = project.shiftMarkers(t0, delta_sec)

log(string.format("Shifted %d keyframes and %d markers from %.2fs by %+.2fs.", kf_count, mk_count, t0, delta_sec))
)lua",
      },
      {
          "batch_accent_color.lua",
          "Batch Accent Color",
          "Applies an RGBA accent color across Bars, ParticleForm, Particles, and Text layers.",
          R"lua(-- Batch Accent Color across Visualizer Layers
local r, g, b, a = 56, 212, 255, 255  -- Iota Cyan

local comp = project.comp()
local touched = 0
for _, layer in ipairs(comp:layers()) do
  if layer.type == "Bars" or layer.type == "ParticleForm" or layer.type == "Particles" then
    layer:setColor("color1", r, g, b, a)
    touched = touched + 1
  elseif layer.type == "Text" then
    layer:setColor("color", r, g, b, a)
    touched = touched + 1
  end
end

log(string.format("Updated accent color on %d layers in '%s'.", touched, comp.name))
)lua",
      },
      {
          "scene_summary.lua",
          "Scene Summary (Read-Only)",
          "Logs audio info, work area, compositions, layers, and keyframe tracks to the console.",
          R"lua(-- Scene Summary (Read-Only Diagnostic)
local wa_s, wa_e, wa_loop = project.workArea()
log(string.format("Project: %s | Audio: '%s' (%.2fs @ %d Hz)",
  project.name(), audio.title(), audio.duration(), audio.sampleRate()))
log(string.format("Work Area: %.2fs .. %.2fs (loop=%s) | Markers: %d | Keyframe Tracks: %d",
  wa_s, wa_e, tostring(wa_loop), #project.markers(), keyframes.trackCount()))

for ci = 1, project.compCount() do
  local comp = project.comp(ci)
  log(string.format("  Comp %d [%s]: %dx%d @ %dfps (%d layers)",
    comp.index, comp.name, comp.width, comp.height, comp.fps, comp:layerCount()))
  for _, layer in ipairs(comp:layers()) do
    log(string.format("    %d. %s (%s) visible=%s in=%.2f out=%.2f",
      layer.index, layer.name, layer.type, tostring(layer:visible()), layer:inPoint(), layer:outPoint()))
  end
end
)lua",
      },
  };
  return kStarters;
}

int installStarterScripts(const std::filesystem::path& dir, bool overwrite) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec) return 0;

  int written = 0;
  for (const auto& s : bundledStarterScripts()) {
    const auto dst = dir / s.filename;
    if (!overwrite && std::filesystem::exists(dst, ec)) {
      continue;
    }
    std::ofstream out(dst, std::ios::binary | std::ios::trunc);
    if (!out) continue;
    out.write(s.code.data(), static_cast<std::streamsize>(s.code.size()));
    if (out.good()) ++written;
  }
  return written;
}

namespace {

constexpr const char* kLiveRegKey = "__iota_live_runtime";

struct LiveImplState {
  std::unordered_map<std::string, ScriptUniformValue> uniforms;
  std::unordered_map<std::string, std::string> textOverrides;
  const LiveFrameContext* activeCtx = nullptr;
  size_t executedInstructions = 0;
  size_t maxInstructions = 200'000;
};

LiveImplState* getLiveState(lua_State* L) {
  lua_getfield(L, LUA_REGISTRYINDEX, kLiveRegKey);
  auto* st = static_cast<LiveImplState*>(lua_touserdata(L, -1));
  lua_pop(L, 1);
  return st;
}

void liveInstructionHook(lua_State* L, lua_Debug* /*ar*/) {
  auto* st = getLiveState(L);
  if (!st) return;
  st->executedInstructions += 2000;
  if (st->maxInstructions > 0 && st->executedInstructions > st->maxInstructions) {
    luaL_error(L,
               "Live script aborted: exceeded instruction budget (%I)",
               static_cast<lua_Integer>(st->maxInstructions));
  }
}

int luaShaderSetFloat(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st) return 0;
  const char* name = luaL_checkstring(L, 1);
  const float val = static_cast<float>(luaL_checknumber(L, 2));
  ScriptUniformValue u;
  u.kind = ScriptUniformValue::Kind::Float;
  u.f[0] = val;
  st->uniforms[name] = u;
  return 0;
}

int luaShaderSetVec2(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st) return 0;
  const char* name = luaL_checkstring(L, 1);
  ScriptUniformValue u;
  u.kind = ScriptUniformValue::Kind::Vec2;
  u.f[0] = static_cast<float>(luaL_checknumber(L, 2));
  u.f[1] = static_cast<float>(luaL_checknumber(L, 3));
  st->uniforms[name] = u;
  return 0;
}

int luaShaderSetVec4(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st) return 0;
  const char* name = luaL_checkstring(L, 1);
  ScriptUniformValue u;
  u.kind = ScriptUniformValue::Kind::Vec4;
  u.f[0] = static_cast<float>(luaL_checknumber(L, 2));
  u.f[1] = static_cast<float>(luaL_checknumber(L, 3));
  u.f[2] = static_cast<float>(luaL_checknumber(L, 4));
  u.f[3] = static_cast<float>(luaL_checknumber(L, 5));
  st->uniforms[name] = u;
  return 0;
}

int luaShaderSetInt(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st) return 0;
  const char* name = luaL_checkstring(L, 1);
  ScriptUniformValue u;
  u.kind = ScriptUniformValue::Kind::Int;
  u.i = static_cast<int>(luaL_checkinteger(L, 2));
  st->uniforms[name] = u;
  return 0;
}

int luaTextSet(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st) return 0;
  size_t nameLen = 0;
  const char* name = luaL_checklstring(L, 1, &nameLen);
  size_t valLen = 0;
  const char* val = luaL_checklstring(L, 2, &valLen);
  st->textOverrides[std::string(name, nameLen)] = std::string(val, valLen);
  return 0;
}

int luaTextTypewrite(lua_State* L) {
  size_t strLen = 0;
  const char* strPtr = luaL_checklstring(L, 1, &strLen);
  const double progress = std::clamp(static_cast<double>(luaL_checknumber(L, 2)), 0.0, 1.0);
  size_t cursorLen = 0;
  const char* cursorPtr = luaL_optlstring(L, 3, "", &cursorLen);

  const std::string_view sv(strPtr, strLen);
  size_t totalCp = 0;
  for (size_t i = 0; i < sv.size(); ++i) {
    if ((static_cast<unsigned char>(sv[i]) & 0xC0u) != 0x80u) {
      ++totalCp;
    }
  }

  const size_t keepCp = (progress >= 0.9999)
                            ? totalCp
                            : static_cast<size_t>(std::floor(progress * static_cast<double>(totalCp) + 1e-6));
  size_t byteEnd = 0;
  size_t seenCp = 0;
  while (byteEnd < sv.size()) {
    if ((static_cast<unsigned char>(sv[byteEnd]) & 0xC0u) != 0x80u) {
      if (seenCp == keepCp) break;
      ++seenCp;
    }
    ++byteEnd;
  }

  std::string out(sv.substr(0, byteEnd));
  if (cursorLen > 0 && progress > 0.0001 && progress < 0.9999) {
    out.append(cursorPtr, cursorLen);
  }
  lua_pushlstring(L, out.data(), out.size());
  return 1;
}

int luaLiveCtxBar(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st || !st->activeCtx) {
    lua_pushnumber(L, 0.0);
    return 1;
  }
  const int idx1 = static_cast<int>(luaL_checkinteger(L, 2));  // arg 1 is ctx table
  const int idx0 = idx1 - 1;
  if (idx0 < 0 || idx0 >= static_cast<int>(st->activeCtx->bars.size())) {
    lua_pushnumber(L, 0.0);
    return 1;
  }
  lua_pushnumber(L, static_cast<lua_Number>(st->activeCtx->bars[static_cast<size_t>(idx0)]));
  return 1;
}

int luaLiveCtxCurrentSection(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st || !st->activeCtx || !st->activeCtx->markers || st->activeCtx->markers->empty()) {
    lua_pushstring(L, "");
    return 1;
  }
  const double t = st->activeCtx->timeSec;
  std::string currentLabel;
  for (const auto& m : *st->activeCtx->markers) {
    if (m.timeSec <= t + 1e-6) {
      currentLabel = m.label;
    } else {
      break;
    }
  }
  lua_pushlstring(L, currentLabel.data(), currentLabel.size());
  return 1;
}

int luaLiveCtxNextMarker(lua_State* L) {
  auto* st = getLiveState(L);
  if (!st || !st->activeCtx || !st->activeCtx->markers) {
    lua_pushnil(L);
    return 1;
  }
  const double t = st->activeCtx->timeSec;
  for (const auto& m : *st->activeCtx->markers) {
    if (m.timeSec > t + 1e-6) {
      lua_pushnumber(L, static_cast<lua_Number>(m.timeSec - t));
      lua_pushlstring(L, m.label.data(), m.label.size());
      return 2;
    }
  }
  lua_pushnil(L);
  return 1;
}

int luaLiveNoopLog(lua_State* /*L*/) {
  return 0;
}

}  // namespace

struct LiveScriptRuntime::Impl {
  lua_State* L = nullptr;
  std::string compiledCode;
  bool compileOk = false;
  std::string lastError;
  LiveImplState state;

  ~Impl() {
    if (L) {
      lua_close(L);
      L = nullptr;
    }
  }

  void resetVm() {
    if (L) {
      lua_close(L);
      L = nullptr;
    }
    compileOk = false;
    L = luaL_newstate();
    if (!L) return;

    lua_pushlightuserdata(L, &state);
    lua_setfield(L, LUA_REGISTRYINDEX, kLiveRegKey);

    openSandboxedLibs(L);

    lua_pushcfunction(L, luaLiveNoopLog);
    lua_setglobal(L, "log");
    lua_pushcfunction(L, luaLiveNoopLog);
    lua_setglobal(L, "print");
    lua_pushcfunction(L, luaLiveNoopLog);
    lua_setglobal(L, "warn");

    static constexpr luaL_Reg kShaderFuncs[] = {
        {"setFloat", luaShaderSetFloat},
        {"setVec2", luaShaderSetVec2},
        {"setVec4", luaShaderSetVec4},
        {"setInt", luaShaderSetInt},
        {nullptr, nullptr},
    };
    registerLibTable(L, "shader", kShaderFuncs);

    static constexpr luaL_Reg kTextFuncs[] = {
        {"set", luaTextSet},
        {"typewrite", luaTextTypewrite},
        {nullptr, nullptr},
    };
    registerLibTable(L, "text", kTextFuncs);
    lua_sethook(L, liveInstructionHook, LUA_MASKCOUNT, 2000);

    // Pre-allocate reusable `ctx` table in the Lua registry so evaluateFrame()
    // only updates scalar fields in place instead of allocating every frame.
    lua_createtable(L, 0, 18);
    lua_pushcfunction(L, luaLiveCtxBar);
    lua_setfield(L, -2, "bar");
    lua_pushcfunction(L, luaLiveCtxCurrentSection);
    lua_setfield(L, -2, "currentSection");
    lua_pushcfunction(L, luaLiveCtxNextMarker);
    lua_setfield(L, -2, "nextMarker");
    lua_setfield(L, LUA_REGISTRYINDEX, "iota_live_ctx_table");
  }
};

LiveScriptRuntime::LiveScriptRuntime() : impl_(std::make_unique<Impl>()) {}
LiveScriptRuntime::~LiveScriptRuntime() = default;

void LiveScriptRuntime::clear() {
  impl_->state.uniforms.clear();
  impl_->state.textOverrides.clear();
  impl_->lastError.clear();
}

const std::unordered_map<std::string, ScriptUniformValue>& LiveScriptRuntime::uniforms() const noexcept {
  return impl_->state.uniforms;
}

const std::unordered_map<std::string, std::string>& LiveScriptRuntime::textOverrides() const noexcept {
  return impl_->state.textOverrides;
}

const std::string& LiveScriptRuntime::lastError() const noexcept {
  return impl_->lastError;
}

bool LiveScriptRuntime::evaluateFrame(std::string_view code, const LiveFrameContext& ctx) {
  impl_->state.uniforms.clear();
  impl_->state.textOverrides.clear();
  if (code.empty()) {
    impl_->lastError.clear();
    return true;
  }

  if (!impl_->L || impl_->compiledCode != code) {
    impl_->compiledCode.assign(code);
    impl_->resetVm();
    if (!impl_->L) {
      impl_->lastError = "Failed to allocate Lua state";
      return false;
    }
    impl_->state.executedInstructions = 0;
    impl_->state.maxInstructions = ctx.maxInstructions;
    int status = luaL_loadbuffer(impl_->L, code.data(), code.size(), "live_script.lua");
    if (status == LUA_OK) {
      status = lua_pcall(impl_->L, 0, 0, 0);
    }
    if (status != LUA_OK) {
      const char* msg = lua_tostring(impl_->L, -1);
      impl_->lastError = msg ? msg : "Lua compile error";
      lua_pop(impl_->L, 1);
      impl_->compileOk = false;
      return false;
    }
    impl_->compileOk = true;
    impl_->lastError.clear();
  }

  if (!impl_->compileOk || !impl_->L) {
    return false;
  }

  lua_State* L = impl_->L;
  lua_getglobal(L, "on_frame");
  if (!lua_isfunction(L, -1)) {
    lua_pop(L, 1);
    impl_->lastError = "Live script must define function on_frame(ctx)";
    return false;
  }

  impl_->state.activeCtx = &ctx;
  impl_->state.executedInstructions = 0;
  impl_->state.maxInstructions = ctx.maxInstructions;

  const double dur = std::max(0.0, ctx.durationSec);
  const double progress = (dur > 1e-6) ? std::clamp(ctx.timeSec / dur, 0.0, 1.0) : 0.0;

  lua_getfield(L, LUA_REGISTRYINDEX, "iota_live_ctx_table");
  if (!lua_istable(L, -1)) {
    lua_pop(L, 1);
    lua_createtable(L, 0, 18);
    lua_pushcfunction(L, luaLiveCtxBar);
    lua_setfield(L, -2, "bar");
    lua_pushcfunction(L, luaLiveCtxCurrentSection);
    lua_setfield(L, -2, "currentSection");
    lua_pushcfunction(L, luaLiveCtxNextMarker);
    lua_setfield(L, -2, "nextMarker");
    lua_pushvalue(L, -1);
    lua_setfield(L, LUA_REGISTRYINDEX, "iota_live_ctx_table");
  }
  lua_pushnumber(L, static_cast<lua_Number>(ctx.timeSec));
  lua_setfield(L, -2, "time");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.dtSec));
  lua_setfield(L, -2, "dt");
  lua_pushnumber(L, static_cast<lua_Number>(dur));
  lua_setfield(L, -2, "duration");
  lua_pushnumber(L, static_cast<lua_Number>(progress));
  lua_setfield(L, -2, "progress");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.beat));
  lua_setfield(L, -2, "beat");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.soundKeys[0]));
  lua_setfield(L, -2, "r1");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.soundKeys[1]));
  lua_setfield(L, -2, "r2");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.soundKeys[2]));
  lua_setfield(L, -2, "r3");
  lua_pushboolean(L, ctx.isPlaying ? 1 : 0);
  lua_setfield(L, -2, "isPlaying");
  lua_pushboolean(L, ctx.isExporting ? 1 : 0);
  lua_setfield(L, -2, "isExporting");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.workAreaStartSec));
  lua_setfield(L, -2, "workAreaStart");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.workAreaEndSec));
  lua_setfield(L, -2, "workAreaEnd");
  lua_pushinteger(L, static_cast<lua_Integer>(ctx.bars.size()));
  lua_setfield(L, -2, "barCount");
  lua_pushinteger(L, static_cast<lua_Integer>(ctx.markers ? ctx.markers->size() : 0));
  lua_setfield(L, -2, "markerCount");
  lua_pushlstring(L, ctx.trackTitle.data(), ctx.trackTitle.size());
  lua_setfield(L, -2, "title");
  lua_pushlstring(L, ctx.trackArtist.data(), ctx.trackArtist.size());
  lua_setfield(L, -2, "artist");
  lua_pushlstring(L, ctx.trackAlbum.data(), ctx.trackAlbum.size());
  lua_setfield(L, -2, "album");
  lua_pushlstring(L, ctx.activeLyric.data(), ctx.activeLyric.size());
  lua_setfield(L, -2, "lyric");
  lua_pushlstring(L, ctx.nextLyric.data(), ctx.nextLyric.size());
  lua_setfield(L, -2, "nextLyric");
  lua_pushnumber(L, static_cast<lua_Number>(ctx.lyricProgress));
  lua_setfield(L, -2, "lyricProgress");

  const int callStatus = lua_pcall(L, 1, 0, 0);
  impl_->state.activeCtx = nullptr;
  if (callStatus != LUA_OK) {
    const char* msg = lua_tostring(L, -1);
    impl_->lastError = msg ? msg : "Lua runtime error";
    lua_pop(L, 1);
    impl_->state.uniforms.clear();
    impl_->state.textOverrides.clear();
    return false;
  }

  impl_->lastError.clear();
  return true;
}

std::string_view defaultLiveScriptTemplate() {
  return R"lua(-- Live Per-Frame Shader Hook (runs in preview & offline export)
-- Declare `uniform float u_outro;` or `uniform float u_energy;` in any CustomShader!

function on_frame(ctx)
  -- Automatic 5-second outro fade [0..1] that adapts to any song length
  local outro = 0.0
  if ctx.duration > 5.0 and ctx.time > (ctx.duration - 5.0) then
    outro = math.min(1.0, math.max(0.0, (ctx.time - (ctx.duration - 5.0)) / 5.0))
  end
  shader.setFloat("u_outro", outro)

  -- Combined beat + SoundKeys R1 energy
  shader.setFloat("u_energy", ctx.beat * 0.5 + ctx.r1 * 0.5)
end
)lua";
}

}  // namespace iota::script
