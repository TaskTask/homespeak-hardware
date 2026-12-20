// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Each 1.0 fixture, and the same pages encoded as protocol 2 by the reference encoder (tools/protocol2/p2enc.py,
// test/fixtures/p2/*.p2), must give the same page model: the firmware and the encoder agree on the wire format.
// Regenerate the .p2 files with `python3 -I tools/protocol2/p2enc.py fixtures`.
#include <unity.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "core/p2.h"
#include "core/page_model.h"
#include "core/protocol.h"

void setUp() {}
void tearDown() {}

namespace {

std::string slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void feed_1_0(PanelState& st, const std::string& path) {
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#' || line[0] == '@') continue;
    st.apply(parse_command(line));
  }
}

void no_send(const std::string&) {}

void feed_p2(PanelState& st, P2Session& s, const std::string& path) {
  const std::string b = slurp(path);
  TEST_ASSERT_TRUE_MESSAGE(!b.empty(), path.c_str());
  s.on_link(true, 0);
  size_t i = 0;
  while (i + 2 <= b.size()) {
    const size_t n = (static_cast<unsigned char>(b[i]) << 8) | static_cast<unsigned char>(b[i + 1]);
    TEST_ASSERT_TRUE(i + 2 + n <= b.size());
    const uint8_t r = s.on_message(reinterpret_cast<const uint8_t*>(b.data() + i + 2), n, 1000);
    TEST_ASSERT_FALSE_MESSAGE(r & P2Session::kRefused, path.c_str());
    i += 2 + n;
  }
  TEST_ASSERT_EQUAL(b.size(), i);
  (void)st;
}

#define EQ_STR(a, b) TEST_ASSERT_EQUAL_STRING((a).c_str(), (b).c_str())

void same_nav(const NavButton& a, const NavButton& b) {
  TEST_ASSERT_EQUAL(a.entity.empty(), b.entity.empty());
  TEST_ASSERT_EQUAL_HEX32(a.icon, b.icon);
  TEST_ASSERT_EQUAL(a.color, b.color);
}

void same_list(const CardList& a, const CardList& b) {
  EQ_STR(a.title, b.title);
  same_nav(a.prev, b.prev);
  same_nav(a.next, b.next);
  TEST_ASSERT_EQUAL(a.items.size(), b.items.size());
  for (size_t i = 0; i < a.items.size(); ++i) {
    const Item &x = a.items[i], &y = b.items[i];
    EQ_STR(x.type, y.type);
    EQ_STR(x.name, y.name);
    EQ_STR(x.value, y.value);
    EQ_STR(x.icon_text, y.icon_text);
    TEST_ASSERT_EQUAL_HEX32(x.icon, y.icon);
    TEST_ASSERT_EQUAL(x.color, y.color);
    TEST_ASSERT_EQUAL(x.entity.empty() || x.type == "delete", y.entity.empty());
  }
}

void same_thermo(const Thermo& a, const Thermo& b) {
  EQ_STR(a.title, b.title);
  same_nav(a.prev, b.prev);
  same_nav(a.next, b.next);
  EQ_STR(a.current, b.current);
  EQ_STR(a.state, b.state);
  EQ_STR(a.lbl_current, b.lbl_current);
  EQ_STR(a.lbl_state, b.lbl_state);
  EQ_STR(a.lbl_action, b.lbl_action);
  TEST_ASSERT_EQUAL(a.target, b.target);
  TEST_ASSERT_EQUAL(a.target2, b.target2);
  TEST_ASSERT_EQUAL(a.min, b.min);
  TEST_ASSERT_EQUAL(a.max, b.max);
  TEST_ASSERT_EQUAL(a.step, b.step);
  TEST_ASSERT_EQUAL_HEX32(a.unit_icon, b.unit_icon);
  TEST_ASSERT_EQUAL(a.has_detail, b.has_detail);
  TEST_ASSERT_EQUAL(a.modes.size(), b.modes.size());
  for (size_t i = 0; i < a.modes.size(); ++i) {
    TEST_ASSERT_EQUAL_HEX32(a.modes[i].icon, b.modes[i].icon);
    TEST_ASSERT_EQUAL(a.modes[i].color, b.modes[i].color);
    TEST_ASSERT_EQUAL(a.modes[i].active, b.modes[i].active);
    EQ_STR(a.modes[i].mode, b.modes[i].mode);
  }
}

void same_data(const DataPage& a, const DataPage& b) {
  EQ_STR(a.title, b.title);
  same_nav(a.prev, b.prev);
  same_nav(a.next, b.next);
  EQ_STR(a.layout, b.layout);
  TEST_ASSERT_EQUAL(a.page, b.page);
  TEST_ASSERT_EQUAL(a.pages, b.pages);
  TEST_ASSERT_EQUAL(a.problems, b.problems);
  TEST_ASSERT_EQUAL(a.problem_level, b.problem_level);
  TEST_ASSERT_EQUAL(a.sections.size(), b.sections.size());
  for (size_t s = 0; s < a.sections.size(); ++s) {
    const DataSection &x = a.sections[s], &y = b.sections[s];
    EQ_STR(x.type, y.type);
    EQ_STR(x.title, y.title);
    EQ_STR(x.summary, y.summary);
    TEST_ASSERT_EQUAL(x.columns, y.columns);
    TEST_ASSERT_EQUAL(x.items.size(), y.items.size());
    for (size_t i = 0; i < x.items.size(); ++i) {
      const DataItem &p = x.items[i], &q = y.items[i];
      EQ_STR(p.label, q.label);
      EQ_STR(p.value, q.value);
      EQ_STR(p.unit, q.unit);
      EQ_STR(p.sub, q.sub);
      EQ_STR(p.stat2, q.stat2);
      EQ_STR(p.state, q.state);
      TEST_ASSERT_EQUAL(p.level, q.level);
      TEST_ASSERT_EQUAL(p.permille, q.permille);
      TEST_ASSERT_EQUAL(p.trend, q.trend);
      TEST_ASSERT_EQUAL_HEX32(p.icon, q.icon);
    }
    TEST_ASSERT_EQUAL(x.trends.size(), y.trends.size());
    for (size_t t = 0; t < x.trends.size(); ++t) {
      EQ_STR(x.trends[t].lo, y.trends[t].lo);
      EQ_STR(x.trends[t].hi, y.trends[t].hi);
      TEST_ASSERT_EQUAL(x.trends[t].points.size(), y.trends[t].points.size());
      for (size_t k = 0; k < x.trends[t].points.size(); ++k) {
        // 255 is "no data" in protocol 2, so a 1.0 point of 255 arrives as 254.
        const int want = x.trends[t].points[k] == 255 ? 254 : x.trends[t].points[k];
        TEST_ASSERT_EQUAL(want, y.trends[t].points[k]);
      }
    }
  }
}

void same_saver(const Screensaver& a, const Screensaver& b) {
  EQ_STR(a.date, b.date);
  TEST_ASSERT_EQUAL(a.weather.size(), b.weather.size());
  for (size_t i = 0; i < a.weather.size(); ++i) {
    EQ_STR(a.weather[i].name, b.weather[i].name);
    EQ_STR(a.weather[i].value, b.weather[i].value);
    EQ_STR(a.weather[i].icon_text, b.weather[i].icon_text);
    TEST_ASSERT_EQUAL_HEX32(a.weather[i].icon, b.weather[i].icon);
    TEST_ASSERT_EQUAL(a.weather[i].color, b.weather[i].color);
  }
  for (int k = 0; k < 2; ++k) {
    TEST_ASSERT_EQUAL_HEX32(a.status_icon[k], b.status_icon[k]);
    TEST_ASSERT_EQUAL(a.status_color[k], b.status_color[k]);
  }
}

void check(const char* name, const char* txt_dir) {
  const std::string dir = NS_FIXTURE_DIR;
  PanelState a, b;
  feed_1_0(a, dir + txt_dir + name + ".txt");
  P2Session s(&b, no_send);
  feed_p2(b, s, dir + "/p2/" + name + ".p2");
  TEST_ASSERT_TRUE_MESSAGE(a.ready(), name);
  TEST_ASSERT_TRUE_MESSAGE(b.ready(), name);
  EQ_STR(a.page(), b.page());
  const std::string& p = a.page();
  if (p == "cardThermo") {
    same_thermo(a.thermo(), b.thermo());
  } else if (p == "cardData") {
    same_data(a.data(), b.data());
  } else if (p == "screensaver") {
    same_saver(a.screensaver(), b.screensaver());
  } else {
    same_list(a.list(), b.list());
  }
  TEST_ASSERT_EQUAL(a.dimmode().dim_pct, b.dimmode().dim_pct);
  TEST_ASSERT_EQUAL(a.dimmode().active_pct, b.dimmode().active_pct);
  TEST_ASSERT_EQUAL(a.dimmode().bg, b.dimmode().bg);
  TEST_ASSERT_EQUAL(a.has_timeout(), b.has_timeout());
  TEST_ASSERT_EQUAL(a.timeout_s(), b.timeout_s());
}

}  // namespace

static void test_grid_bedroom() { check("grid_bedroom", "/"); }
static void test_grid_bathroom() { check("grid_bathroom", "/"); }
static void test_entities_shades() { check("entities_shades", "/"); }
static void test_thermo_ac() { check("thermo_ac", "/"); }
static void test_thermo_floor() { check("thermo_floor", "/"); }
static void test_screensaver() { check("screensaver", "/"); }
static void test_lab_servers() { check("lab_servers", "/p2/"); }
static void test_lab_network_power() { check("lab_network_power", "/p2/"); }
static void test_lab_cameras_alerts() { check("lab_cameras_alerts", "/p2/"); }

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_grid_bedroom);
  RUN_TEST(test_grid_bathroom);
  RUN_TEST(test_entities_shades);
  RUN_TEST(test_thermo_ac);
  RUN_TEST(test_thermo_floor);
  RUN_TEST(test_screensaver);
  RUN_TEST(test_lab_servers);
  RUN_TEST(test_lab_network_power);
  RUN_TEST(test_lab_cameras_alerts);
  return UNITY_END();
}
