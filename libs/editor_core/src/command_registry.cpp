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

#include "iota/editor_core/command_registry.hpp"

#include <cctype>

namespace iota::editor_core {

namespace {

bool containsIgnoreCase(std::string_view haystack, std::string_view needle) noexcept {
  if (needle.empty()) return true;
  if (haystack.size() < needle.size()) return false;
  for (size_t i = 0; i <= haystack.size() - needle.size(); ++i) {
    bool match = true;
    for (size_t j = 0; j < needle.size(); ++j) {
      if (std::tolower(static_cast<unsigned char>(haystack[i + j])) !=
          std::tolower(static_cast<unsigned char>(needle[j]))) {
        match = false;
        break;
      }
    }
    if (match) return true;
  }
  return false;
}

}  // namespace

void CommandRegistry::registerCommand(CommandDescriptor desc) {
  if (desc.id.empty()) return;
  if (const auto it = indexById_.find(desc.id); it != indexById_.end()) {
    commands_[it->second] = std::move(desc);
    return;
  }
  const size_t idx = commands_.size();
  indexById_.emplace(desc.id, idx);
  commands_.push_back(std::move(desc));
}

void CommandRegistry::clear() {
  commands_.clear();
  indexById_.clear();
}

const CommandDescriptor* CommandRegistry::find(std::string_view id) const noexcept {
  const auto it = indexById_.find(std::string(id));
  if (it == indexById_.end()) {
    return nullptr;
  }
  return &commands_[it->second];
}

bool CommandRegistry::canExecute(std::string_view id) const {
  const auto* cmd = find(id);
  if (!cmd || !cmd->execute) {
    return false;
  }
  return cmd->isEnabled ? cmd->isEnabled() : true;
}

bool CommandRegistry::execute(std::string_view id) const {
  const auto* cmd = find(id);
  if (!cmd || !cmd->execute) {
    return false;
  }
  if (cmd->isEnabled && !cmd->isEnabled()) {
    return false;
  }
  cmd->execute();
  return true;
}

std::vector<const CommandDescriptor*> CommandRegistry::search(std::string_view query) const {
  std::vector<const CommandDescriptor*> out;
  out.reserve(commands_.size());
  for (const auto& cmd : commands_) {
    if (query.empty() ||
        containsIgnoreCase(cmd.label, query) ||
        containsIgnoreCase(cmd.category, query) ||
        containsIgnoreCase(cmd.id, query) ||
        containsIgnoreCase(cmd.defaultShortcut, query)) {
      out.push_back(&cmd);
    }
  }
  return out;
}

}  // namespace iota::editor_core
