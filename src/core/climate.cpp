// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/climate.h"

#include <cctype>
#include <cstdio>

namespace {
std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
std::string trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  const size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}
// The add-on's state text is "<action>\n(<state>)" or just "<state>".
void split_state(const std::string& s, std::string* action, std::string* state) {
  const size_t nl = s.find('\n');
  if (nl == std::string::npos) {
    *action = "";
    *state = trim(s);
    return;
  }
  *action = trim(s.substr(0, nl));
  std::string st = trim(s.substr(nl + 1));
  if (st.size() >= 2 && st.front() == '(' && st.back() == ')') st = st.substr(1, st.size() - 2);
  *state = st;
}
}  // namespace

std::string thermo_active_mode(const Thermo& t) {
  for (const auto& m : t.modes) {
    if (m.active) return m.mode;
  }
  return "";
}

bool thermo_is_off(const Thermo& t) {
  const std::string active = thermo_active_mode(t);
  if (!active.empty()) return active == "off";
  std::string action, state;
  split_state(t.state, &action, &state);
  return lower(state) == "off";
}

std::string thermo_status(const Thermo& t) {
  if (thermo_is_off(t)) return "Off";
  std::string action, state;
  split_state(t.state, &action, &state);
  // An idle-but-on unit whose integration reports hvac_action "off" reads better as its mode.
  if (!action.empty() && lower(action) != "off") return action;
  if (!state.empty()) return state;
  const std::string active = thermo_active_mode(t);
  return active.empty() ? "" : hvac_mode_label(active);
}

std::string thermo_resume_mode(const std::vector<ThermoMode>& modes, const std::string& remembered) {
  if (!remembered.empty() && remembered != "off") {
    for (const auto& m : modes) {
      if (m.mode == remembered) return remembered;
    }
  }
  for (const auto& m : modes) {
    if (m.mode == "cool") return m.mode;  // cooling is the default when the entity offers it
  }
  for (const auto& m : modes) {
    if (m.mode != "off" && !m.mode.empty()) return m.mode;
  }
  return "";
}

std::string hvac_mode_label(const std::string& mode) {
  if (mode == "heat_cool") return "Heat/Cool";
  if (mode == "fan_only") return "Fan";
  std::string s = mode;
  for (char& c : s) {
    if (c == '_') c = ' ';
  }
  if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
  return s;
}

std::string mode_memory_key(const std::string& entity) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (unsigned char c : entity) {
    h ^= c;
    h *= 16777619u;
  }
  char buf[12];
  std::snprintf(buf, sizeof(buf), "m%08x", static_cast<unsigned>(h));
  return buf;
}
