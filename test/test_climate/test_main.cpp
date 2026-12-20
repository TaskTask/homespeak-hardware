// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <fstream>
#include <sstream>
#include <string>

#include "core/climate.h"
#include "core/page_model.h"
#include "core/protocol.h"

void setUp() {}
void tearDown() {}

namespace {
Thermo load(const char* name) {
  std::ifstream f(std::string(NS_FIXTURE_DIR) + "/" + name);
  PanelState st;
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty()) st.apply(parse_command(line));
  }
  return st.thermo();
}
ThermoMode mode(const char* m, bool active = false) {
  ThermoMode x;
  x.mode = m;
  x.active = active;
  return x;
}
}  // namespace

static void test_ac_fixture_is_off() {
  const Thermo t = load("thermo_ac.txt");  // "Off\n(Off)" with the off mode active
  TEST_ASSERT_EQUAL_STRING("off", thermo_active_mode(t).c_str());
  TEST_ASSERT_TRUE(thermo_is_off(t));
  TEST_ASSERT_EQUAL_STRING("Off", thermo_status(t).c_str());
  TEST_ASSERT_EQUAL_STRING("cool", thermo_resume_mode(t.modes, "").c_str());  // cool by default
  TEST_ASSERT_EQUAL_STRING("heat_cool", thermo_resume_mode(t.modes, "heat_cool").c_str());
}

static void test_floor_fixture_idle_but_off() {
  const Thermo t = load("thermo_floor.txt");  // "Idle\n(Off)" with off active
  TEST_ASSERT_TRUE(thermo_is_off(t));
  TEST_ASSERT_EQUAL_STRING("Off", thermo_status(t).c_str());
  TEST_ASSERT_EQUAL_STRING("heat", thermo_resume_mode(t.modes, "").c_str());
}

static void test_status_when_running() {
  Thermo t;
  t.modes = {mode("off"), mode("cool", true)};
  t.state = "Cooling\n(Cool)";
  TEST_ASSERT_FALSE(thermo_is_off(t));
  TEST_ASSERT_EQUAL_STRING("Cooling", thermo_status(t).c_str());
  t.state = "Idle\n(Cool)";
  TEST_ASSERT_EQUAL_STRING("Idle", thermo_status(t).c_str());
  t.state = "Off\n(Cool)";  // on, but the integration reports hvac_action off
  TEST_ASSERT_EQUAL_STRING("Cool", thermo_status(t).c_str());
  t.state = "Cool";  // no hvac_action at all
  TEST_ASSERT_EQUAL_STRING("Cool", thermo_status(t).c_str());
}

static void test_off_without_active_mode_uses_state() {
  Thermo t;
  t.modes = {mode("off"), mode("heat")};
  t.state = "Off";
  TEST_ASSERT_TRUE(thermo_is_off(t));
  t.state = "Heating\n(Heat)";
  TEST_ASSERT_FALSE(thermo_is_off(t));
}

static void test_resume_mode() {
  const std::vector<ThermoMode> m = {mode("off"), mode("heat_cool"), mode("cool"), mode("dry")};
  TEST_ASSERT_EQUAL_STRING("dry", thermo_resume_mode(m, "dry").c_str());
  TEST_ASSERT_EQUAL_STRING("heat_cool", thermo_resume_mode(m, "heat_cool").c_str()); // saved wins
  TEST_ASSERT_EQUAL_STRING("cool", thermo_resume_mode(m, "").c_str());     // nothing remembered: cool
  TEST_ASSERT_EQUAL_STRING("cool", thermo_resume_mode(m, "off").c_str());  // never resume off
  TEST_ASSERT_EQUAL_STRING("cool", thermo_resume_mode(m, "heat").c_str()); // no longer offered
  // Without cool (Heated Floors), the first non-off mode as before.
  const std::vector<ThermoMode> floors = {mode("off"), mode("heat")};
  TEST_ASSERT_EQUAL_STRING("heat", thermo_resume_mode(floors, "").c_str());
  TEST_ASSERT_EQUAL_STRING("", thermo_resume_mode({mode("off")}, "").c_str());
}

static void test_labels_and_keys() {
  TEST_ASSERT_EQUAL_STRING("Heat/Cool", hvac_mode_label("heat_cool").c_str());
  TEST_ASSERT_EQUAL_STRING("Fan", hvac_mode_label("fan_only").c_str());
  TEST_ASSERT_EQUAL_STRING("Cool", hvac_mode_label("cool").c_str());
  const std::string k = mode_memory_key("climate.bedroom_ac");
  TEST_ASSERT_EQUAL(9, k.size());
  TEST_ASSERT_TRUE(k != mode_memory_key("climate.floor_heat"));
  TEST_ASSERT_EQUAL_STRING(k.c_str(), mode_memory_key("climate.bedroom_ac").c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_ac_fixture_is_off);
  RUN_TEST(test_floor_fixture_idle_but_off);
  RUN_TEST(test_status_when_running);
  RUN_TEST(test_off_without_active_mode_uses_state);
  RUN_TEST(test_resume_mode);
  RUN_TEST(test_labels_and_keys);
  return UNITY_END();
}
