// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/mode_store.h"

#include <Preferences.h>

#include <map>

#include "core/climate.h"

namespace {
std::map<std::string, std::string> g_cache;  // entity -> mode, as read from or written to NVS
}

std::string mode_store_get(const std::string& entity) {
  auto it = g_cache.find(entity);
  if (it != g_cache.end()) return it->second;
  Preferences p;
  std::string v;
  if (p.begin("hvac", true)) {
    v = p.getString(mode_memory_key(entity).c_str(), "").c_str();
    p.end();
  }
  g_cache[entity] = v;
  return v;
}

void mode_store_put(const std::string& entity, const std::string& mode) {
  if (mode.empty() || mode == "off" || mode_store_get(entity) == mode) return;
  g_cache[entity] = mode;
  Preferences p;
  if (p.begin("hvac", false)) {
    p.putString(mode_memory_key(entity).c_str(), mode.c_str());
    p.end();
  }
}
