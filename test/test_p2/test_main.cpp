// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <cmath>
#include <random>
#include <utility>
#include <string>
#include <vector>

#include "core/cbor.h"
#include "core/clock_source.h"
#include "core/p2.h"
#include "core/page_model.h"

void setUp() {}
void tearDown() {}

namespace {

std::vector<std::string> g_sent;
void capture(const std::string& m) { g_sent.push_back(m); }

using W = cbor::Writer;

// One CBOR value built by a lambda.
template <typename F>
std::string cb(F f) {
  std::string s;
  W w(&s);
  f(w);
  return s;
}

const uint8_t* u8(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }

// [1, page, hash, body...] where body is the CBOR of type, title, nav, page body.
std::string layout_msg(uint8_t page, const std::string& body, uint32_t* hash_out = nullptr) {
  const uint32_t hash = cbor::fnv1a(u8(body), body.size());
  if (hash_out != nullptr) *hash_out = hash;
  std::string m;
  W w(&m);
  w.array(7);
  w.uint(p2::kLayout);
  w.uint(page);
  w.uint(hash);
  m += body;
  return m;
}

// A grid: 2 items (a light in slot 3, a sensor in slot 4), next nav in slot 1.
std::string grid_body() {
  return cb([](W& w) {
    w.uint(p2::kGrid);
    w.text("Bedroom");
    w.array(2);
    w.array(0);
    w.array(3);
    w.uint(1);
    w.uint(0x0142);  // MDI index
    w.uint(65535);
    w.array(2);
    w.array(5);
    w.uint(3);
    w.uint(1);  // light
    w.uint(0x0335);
    w.uint(17299);
    w.text("Ceiling");
    w.array(5);
    w.uint(4);
    w.text("text");
    w.text("21");  // a value in the icon's place
    w.uint(65535);
    w.text("Temp");
  });
}

std::string show_msg(uint8_t page, uint32_t hash, uint32_t seq = 1) {
  return cb([&](W& w) {
    w.array(4);
    w.uint(p2::kShow);
    w.uint(page);
    w.uint(hash);
    w.uint(seq);
  });
}

struct Change {
  uint32_t slot, fid;
  std::string text;  // text value, unless num_set
  bool num_set = false;
  int64_t num = 0;
};

std::string changes_msg(uint8_t kind, uint8_t page, uint32_t seq, const std::vector<Change>& cs) {
  return cb([&](W& w) {
    w.array(4);
    w.uint(kind);
    w.uint(page);
    w.uint(seq);
    w.array(cs.size());
    for (const auto& c : cs) {
      w.array(3);
      w.uint(c.slot);
      w.uint(c.fid);
      if (c.num_set) {
        w.integer(c.num);
      } else {
        w.text(c.text);
      }
    }
  });
}

Change txt(uint32_t slot, uint32_t fid, const char* v) { return Change{slot, fid, v}; }
Change num(uint32_t slot, uint32_t fid, int64_t v) { return Change{slot, fid, "", true, v}; }

uint32_t kind_of(const std::string& m) {
  cbor::Reader r(u8(m), m.size());
  uint32_t n, k;
  if (!r.read_array(&n) || !r.read_uint(&k)) return 999;
  return k;
}

uint8_t feed(P2Session& s, const std::string& m, uint32_t now = 1000) { return s.on_message(u8(m), m.size(), now); }

// A session with the grid shown and its state applied.
struct Fixture {
  PanelState st;
  P2Session s{&st, capture};
  uint32_t hash = 0;
  Fixture() {
    g_sent.clear();
    s.on_link(true, 0);
    feed(s, layout_msg(1, grid_body(), &hash));
    feed(s, show_msg(1, hash));
    feed(s, changes_msg(p2::kState, 1, 1,
                        {txt(3, p2::kValue, "1"), num(3, p2::kColor, 65024), txt(4, p2::kValue, "21 °C")}));
  }
};

}  // namespace

static void test_hello_announces_version_caps_and_cache() {
  PanelState st;
  P2Session s(&st, capture);
  DeviceInfo d;
  d.firmware = "abc123";
  d.board = "sunton-4.3";
  d.width = 800;
  d.height = 480;
  d.voice = true;
  s.set_device(d);
  uint32_t hash;
  const std::string body = grid_body();
  s.on_link(true, 0);
  feed(s, layout_msg(1, body, &hash));
  g_sent.clear();
  s.on_link(false, 10);
  s.on_link(true, 20);  // a reconnect: the cache is kept and listed
  TEST_ASSERT_EQUAL(1, g_sent.size());
  const std::string& h = g_sent[0];
  TEST_ASSERT_TRUE(cbor::validate(u8(h), h.size()));
  cbor::Reader r(u8(h), h.size());
  uint32_t n, kind, vn, major, minor, w, ht, hn, h0;
  std::string_view fw, board, caps;
  TEST_ASSERT_TRUE(r.read_array(&n) && r.read_uint(&kind) && r.read_array(&vn) && r.read_uint(&major) &&
                   r.read_uint(&minor) && r.read_text(&fw) && r.read_text(&board) && r.read_uint(&w) &&
                   r.read_uint(&ht) && r.read_text(&caps) && r.read_array(&hn) && r.read_uint(&h0));
  TEST_ASSERT_EQUAL(p2::kHello, kind);
  TEST_ASSERT_EQUAL(2, major);
  TEST_ASSERT_EQUAL(0, minor);
  TEST_ASSERT_EQUAL(800, w);
  TEST_ASSERT_EQUAL(480, ht);
  TEST_ASSERT_EQUAL_STRING("cardData+touch+doorbell+voice+photo+layout+swipe+backlight-pwm+ota",
                           std::string(caps).c_str());
  TEST_ASSERT_EQUAL(1, hn);
  TEST_ASSERT_EQUAL_HEX32(hash, h0);
}

static void test_layout_show_state_builds_the_page() {
  Fixture f;
  const CardList& l = f.st.list();
  TEST_ASSERT_TRUE(f.s.active());
  TEST_ASSERT_EQUAL_STRING("cardGrid", f.st.page().c_str());
  TEST_ASSERT_TRUE(f.st.ready());
  TEST_ASSERT_EQUAL_STRING("Bedroom", l.title.c_str());
  TEST_ASSERT_TRUE(l.prev.entity.empty());
  TEST_ASSERT_EQUAL_STRING("#1", l.next.entity.c_str());
  TEST_ASSERT_EQUAL_HEX32(0xF0142, l.next.icon);
  TEST_ASSERT_EQUAL(2, l.items.size());
  TEST_ASSERT_EQUAL_STRING("light", l.items[0].type.c_str());
  TEST_ASSERT_EQUAL_STRING("#3", l.items[0].entity.c_str());
  TEST_ASSERT_EQUAL_HEX32(0xF0335, l.items[0].icon);
  TEST_ASSERT_EQUAL_STRING("1", l.items[0].value.c_str());
  TEST_ASSERT_EQUAL(65024, l.items[0].color);
  TEST_ASSERT_EQUAL_STRING("text", l.items[1].type.c_str());
  TEST_ASSERT_EQUAL_STRING("21", l.items[1].icon_text.c_str());
  TEST_ASSERT_EQUAL_STRING("21 °C", l.items[1].value.c_str());
  // The state was acked at once: [34, 1, 1].
  TEST_ASSERT_EQUAL(p2::kAck, kind_of(g_sent.back()));
}

static void test_page_waits_for_its_state() {
  PanelState st;
  P2Session s(&st, capture);
  uint32_t hash;
  s.on_link(true, 0);
  feed(s, layout_msg(1, grid_body(), &hash));
  feed(s, show_msg(1, hash));
  TEST_ASSERT_EQUAL_STRING("cardGrid", st.page().c_str());
  TEST_ASSERT_FALSE(st.ready());  // the UI keeps the old page until the state is in
}

static void test_unknown_hash_asks_for_the_layout() {
  PanelState st;
  P2Session s(&st, capture);
  s.on_link(true, 0);
  g_sent.clear();
  const std::string body = grid_body();
  const uint32_t hash = cbor::fnv1a(u8(body), body.size());
  feed(s, show_msg(5, hash));
  TEST_ASSERT_EQUAL(1, g_sent.size());
  TEST_ASSERT_EQUAL(p2::kNeed, kind_of(g_sent[0]));
  TEST_ASSERT_TRUE(st.page().empty());
  feed(s, layout_msg(5, body));  // the answer: the layout, then the state
  TEST_ASSERT_EQUAL_STRING("cardGrid", st.page().c_str());
  TEST_ASSERT_EQUAL(5, s.page_id());
  feed(s, changes_msg(p2::kState, 5, 9, {txt(3, p2::kValue, "0")}));
  TEST_ASSERT_TRUE(st.ready());
  TEST_ASSERT_EQUAL_STRING("0", st.list().items[0].value.c_str());
}

static void test_delta_updates_in_order_and_resyncs_on_a_gap() {
  Fixture f;
  g_sent.clear();
  const uint32_t rev = f.st.revision();
  feed(f.s, changes_msg(p2::kDelta, 1, 2, {txt(3, p2::kValue, "0"), num(3, p2::kColor, 17299)}));
  TEST_ASSERT_EQUAL_STRING("0", f.st.list().items[0].value.c_str());
  TEST_ASSERT_EQUAL(17299, f.st.list().items[0].color);
  TEST_ASSERT_TRUE(f.st.revision() != rev);
  TEST_ASSERT_EQUAL(0, g_sent.size());  // the ack waits
  f.s.loop(1050);
  TEST_ASSERT_EQUAL(0, g_sent.size());
  f.s.loop(1100);  // 100 ms idle
  TEST_ASSERT_EQUAL(1, g_sent.size());
  TEST_ASSERT_EQUAL(p2::kAck, kind_of(g_sent[0]));
  // A repeat is ignored; a gap asks for the state again.
  g_sent.clear();
  feed(f.s, changes_msg(p2::kDelta, 1, 2, {txt(3, p2::kValue, "1")}));
  TEST_ASSERT_EQUAL_STRING("0", f.st.list().items[0].value.c_str());
  feed(f.s, changes_msg(p2::kDelta, 1, 4, {txt(3, p2::kValue, "1")}));
  TEST_ASSERT_EQUAL_STRING("0", f.st.list().items[0].value.c_str());
  TEST_ASSERT_EQUAL(1, g_sent.size());
  TEST_ASSERT_EQUAL(p2::kResync, kind_of(g_sent[0]));
}

static void test_a_bad_change_applies_nothing() {
  Fixture f;
  g_sent.clear();
  // The second change has a text colour: the whole delta is refused, the first change too.
  const std::string m = changes_msg(p2::kDelta, 1, 2, {txt(3, p2::kValue, "0"), txt(3, p2::kColor, "red")});
  TEST_ASSERT_TRUE(feed(f.s, m) & P2Session::kRefused);
  TEST_ASSERT_EQUAL_STRING("1", f.st.list().items[0].value.c_str());
  TEST_ASSERT_EQUAL(p2::kResync, kind_of(g_sent.back()));
  // Truncated: refused before reading.
  const std::string ok = changes_msg(p2::kDelta, 1, 2, {txt(3, p2::kValue, "0")});
  TEST_ASSERT_TRUE(feed(f.s, ok.substr(0, ok.size() - 1)) & P2Session::kRefused);
  TEST_ASSERT_EQUAL_STRING("1", f.st.list().items[0].value.c_str());
  // Unknown fids and slots are skipped, the rest applies.
  feed(f.s, changes_msg(p2::kDelta, 1, 2, {txt(3, 99, "x"), txt(200, p2::kValue, "y"), txt(3, p2::kValue, "0")}));
  TEST_ASSERT_EQUAL_STRING("0", f.st.list().items[0].value.c_str());
}

static void test_a_layout_with_a_wrong_hash_is_refused() {
  PanelState st;
  P2Session s(&st, capture);
  s.on_link(true, 0);
  std::string body = grid_body();
  std::string m = layout_msg(1, body);
  m[m.size() - 1] = 'X';  // "CeilinX": the bytes no longer match the hash
  TEST_ASSERT_TRUE(feed(s, m) & P2Session::kRefused);
  TEST_ASSERT_EQUAL(0, s.cache().count());
}

static void test_cache_evicts_least_recently_used_within_budget() {
  LayoutCache c;
  std::string blob(5000, 'a');
  TEST_ASSERT_TRUE(c.put(1, u8(blob), blob.size()));
  TEST_ASSERT_TRUE(c.put(2, u8(blob), blob.size()));
  TEST_ASSERT_TRUE(c.put(3, u8(blob), blob.size()));
  const uint8_t* p;
  size_t n;
  TEST_ASSERT_TRUE(c.get(1, &p, &n));  // 1 is now the most recent; 2 the least
  TEST_ASSERT_TRUE(c.put(4, u8(blob), blob.size()));
  TEST_ASSERT_FALSE(c.has(2));
  TEST_ASSERT_TRUE(c.has(1) && c.has(3) && c.has(4));
  TEST_ASSERT_TRUE(c.bytes() <= LayoutCache::kBudget);
  uint32_t hs[8];
  TEST_ASSERT_EQUAL(3, c.hashes(hs, 8));
  TEST_ASSERT_EQUAL(4, hs[0]);
  std::string huge(LayoutCache::kBudget + 1, 'b');
  TEST_ASSERT_FALSE(c.put(9, u8(huge), huge.size()));
}

std::string data_body() {
  // cardData: header slot 2; section 0 stats (slot 10) with items 11, 12 (12 has a trend); section 1 alerts (20).
  return cb([](W& w) {
    w.uint(p2::kData);
    w.text("Servers");
    w.array(2);
    w.array(0);
    w.array(0);
    w.array(5);
    w.text("top-bottom");
    w.integer(0);
    w.uint(3);
    w.uint(2);
    w.array(2);
    w.array(5);
    w.uint(10);
    w.uint(1);  // stats
    w.text("Power");
    w.uint(0);
    w.array(2);
    w.array(5);
    w.uint(11);
    w.uint(0x0241);
    w.text("Closet power");
    w.text("W");
    w.uint(0);
    w.array(5);
    w.uint(12);
    w.uint(0x0242);
    w.text("UPS load");
    w.text("%");
    w.uint(1);
    w.array(5);
    w.uint(20);
    w.text("alerts");
    w.text("Problems");
    w.uint(1);
    w.array(0);
  });
}

static void test_data_page_redraws_sections_in_place() {
  PanelState st;
  P2Session s(&st, capture);
  s.on_link(true, 0);
  uint32_t hash;
  feed(s, layout_msg(2, data_body(), &hash));
  feed(s, show_msg(2, hash));
  const std::string pts = cb([](W& w) {
    w.array(4);
    w.uint(p2::kState);
    w.uint(2);
    w.uint(1);
    w.array(5);
    w.array(3);
    w.uint(11);
    w.uint(p2::kValue);
    w.text("552");
    w.array(3);
    w.uint(12);
    w.uint(p2::kPoints);
    const uint8_t p[4] = {10, 255, 30, 40};
    w.bytes(p, 4);
    w.array(3);
    w.uint(2);
    w.uint(p2::kValue);
    w.uint(1);
    w.array(3);
    w.uint(20);
    w.uint(p2::kRows);
    w.array(1);
    w.array(3);
    w.uint(3);  // critical
    w.text("Disk full");
    w.text("nas");
    w.array(3);
    w.uint(12);
    w.uint(p2::kHi);
    w.text("100 %");
  });
  feed(s, pts);
  const DataPage& d = st.data();
  TEST_ASSERT_TRUE(st.ready());
  TEST_ASSERT_EQUAL_STRING("cardData", st.page().c_str());
  TEST_ASSERT_EQUAL_STRING("top-bottom", d.layout.c_str());
  TEST_ASSERT_EQUAL(3, d.pages);
  TEST_ASSERT_EQUAL(1, d.problems);
  TEST_ASSERT_EQUAL_STRING("#2", d.problems_target.c_str());
  TEST_ASSERT_EQUAL(2, d.sections.size());
  TEST_ASSERT_EQUAL_STRING("stats", d.sections[0].type.c_str());
  TEST_ASSERT_EQUAL_STRING("552", d.sections[0].items[0].value.c_str());
  TEST_ASSERT_TRUE(d.sections[0].items[1].trend);
  TEST_ASSERT_EQUAL(4, d.sections[0].trends[1].points.size());
  TEST_ASSERT_EQUAL(-1, d.sections[0].trends[1].points[1]);
  TEST_ASSERT_EQUAL_STRING("100 %", d.sections[0].trends[1].hi.c_str());
  TEST_ASSERT_EQUAL(1, d.sections[1].items.size());
  TEST_ASSERT_EQUAL_STRING("critical", d.sections[1].items[0].state.c_str());
  // A value change: that section's revision moves, the page's does not (no rebuild).
  const uint32_t page_rev = st.revision();
  const uint32_t sec_rev = d.sections[0].rev;
  feed(s, changes_msg(p2::kDelta, 2, 2, {txt(11, p2::kValue, "558")}));
  TEST_ASSERT_EQUAL_STRING("558", d.sections[0].items[0].value.c_str());
  TEST_ASSERT_EQUAL(page_rev, st.revision());
  TEST_ASSERT_TRUE(d.sections[0].rev != sec_rev);
}

static void test_ui_events_become_protocol_2() {
  Fixture f;
  g_sent.clear();
  TEST_ASSERT_TRUE(f.s.send_event(ev_button("#3", "OnOff", "1")));
  TEST_ASSERT_TRUE(f.s.send_event(ev_button("screensaver", "bExit", "1")));
  TEST_ASSERT_TRUE(f.s.send_event(ev_button("#3", "colorWheel", "1|2|3,4")));
  TEST_ASSERT_TRUE(f.s.send_event(ev_open_detail("popupLight", "#3")));
  TEST_ASSERT_TRUE(f.s.send_event(ev_sleep_reached("cardGrid")));
  TEST_ASSERT_TRUE(f.s.send_event(ev_frame_ack(42)));
  TEST_ASSERT_TRUE(f.s.send_event(ev_render_current_page()));
  DeviceInfo d;
  TEST_ASSERT_FALSE(f.s.send_event(ev_startup(d)));
  TEST_ASSERT_EQUAL(7, g_sent.size());
  const auto expect = [](const std::string& m, const char* hexs) {
    static const char* k = "0123456789abcdef";
    std::string h;
    for (unsigned char c : m) {
      h += k[c >> 4];
      h += k[c & 15];
    }
    TEST_ASSERT_EQUAL_STRING(hexs, h.c_str());
  };
  expect(g_sent[0], "851824010365" "4f6e4f6666" "6131");  // [36, 1, 3, "OnOff", "1"]
  TEST_ASSERT_EQUAL(p2::kTap, kind_of(g_sent[1]));
  {
    cbor::Reader r(u8(g_sent[2]), g_sent[2].size());
    uint32_t n, k, page, slot;
    std::string_view action, value;
    TEST_ASSERT_TRUE(r.read_array(&n) && r.read_uint(&k) && r.read_uint(&page) && r.read_uint(&slot) &&
                     r.read_text(&action) && r.read_text(&value));
    TEST_ASSERT_EQUAL_STRING("1|2|3,4", std::string(value).c_str());  // the value keeps its commas
  }
  expect(g_sent[3], "8318250103");  // [37, 1, 3]
  expect(g_sent[4], "82182601");    // [38, 1]
  expect(g_sent[5], "821827182a");  // [39, 42]
  expect(g_sent[6], "82182301");    // [35, 1]
  // A swipe on the photo page: a tap message on the screensaver, action "swipe", the way as its value.
  g_sent.clear();
  TEST_ASSERT_TRUE(f.s.send_event(ev_button("screensaver", "swipe", "prev")));
  TEST_ASSERT_EQUAL(1, g_sent.size());
  {
    cbor::Reader r(u8(g_sent[0]), g_sent[0].size());
    uint32_t n, k, page;
    std::string_view target, action, value;
    TEST_ASSERT_TRUE(r.read_array(&n) && r.read_uint(&k) && r.read_uint(&page) && r.read_text(&target) &&
                     r.read_text(&action) && r.read_text(&value));
    TEST_ASSERT_EQUAL(p2::kTap, k);
    TEST_ASSERT_EQUAL_STRING("screensaver", std::string(target).c_str());
    TEST_ASSERT_EQUAL_STRING("swipe", std::string(action).c_str());
    TEST_ASSERT_EQUAL_STRING("prev", std::string(value).c_str());
  }
}

static void test_falls_back_to_1_0_after_a_minute_down() {
  Fixture f;
  TEST_ASSERT_TRUE(f.s.active());
  f.s.on_link(false, 10000);
  TEST_ASSERT_FALSE(f.s.take_fallback(10000 + P2Session::kFallbackMs - 1));
  TEST_ASSERT_TRUE(f.s.active());  // still 2.0: 1.0 stays ignored meanwhile
  // Back within the minute: no fallback.
  f.s.on_link(true, 20000);
  TEST_ASSERT_FALSE(f.s.take_fallback(200000));
  f.s.on_link(false, 300000);
  TEST_ASSERT_TRUE(f.s.take_fallback(300000 + P2Session::kFallbackMs));
  TEST_ASSERT_FALSE(f.s.active());
  TEST_ASSERT_FALSE(f.s.take_fallback(500000));  // once
  // The link returns, the server answers: 2.0 again, and the layout is still cached.
  f.s.on_link(true, 600000);
  TEST_ASSERT_TRUE(feed(f.s, show_msg(1, f.hash), 600010) & P2Session::kActivated);
  TEST_ASSERT_EQUAL(1, f.s.cache().count());
}

static void test_release_goes_back_to_1_0_at_once() {
  Fixture f;
  const std::string release = cb([](W& w) {
    w.array(1);
    w.uint(p2::kRelease);
  });
  TEST_ASSERT_TRUE(feed(f.s, release) & P2Session::kReleased);
  TEST_ASSERT_FALSE(f.s.active());
  TEST_ASSERT_FALSE(feed(f.s, release) & P2Session::kReleased);  // once
  // A later show (the switch turned back on) takes the screen again.
  TEST_ASSERT_TRUE(feed(f.s, show_msg(1, f.hash)) & P2Session::kActivated);
}

static void test_screen_settings_and_clock() {
  Fixture f;
  ClockSource clock;
  f.s.set_clock(&clock);
  const std::string dim = cb([](W& w) {
    w.array(3);
    w.uint(p2::kScreen);
    w.uint(p2::kDim);
    w.array(3);
    w.uint(10);
    w.uint(90);
    w.uint(6371);
  });
  feed(f.s, dim);
  TEST_ASSERT_EQUAL(10, f.st.dimmode().dim_pct);
  TEST_ASSERT_EQUAL(90, f.st.dimmode().active_pct);
  const std::string timeout = cb([](W& w) {
    w.array(3);
    w.uint(p2::kScreen);
    w.uint(p2::kTimeout);
    w.uint(45);
  });
  TEST_ASSERT_TRUE(feed(f.s, timeout) & P2Session::kTimeoutChanged);
  TEST_ASSERT_EQUAL(45, f.st.timeout_s());
  const std::string date = cb([](W& w) {
    w.array(3);
    w.uint(p2::kScreen);
    w.uint(p2::kDate);
    w.text("Monday, 14 December");
  });
  feed(f.s, date);
  TEST_ASSERT_EQUAL_STRING("Monday, 14 December", f.st.screensaver().date.c_str());
  const std::string h12 = cb([](W& w) {
    w.array(3);
    w.uint(p2::kScreen);
    w.uint(p2::kClock12h);
    w.uint(1);
  });
  feed(f.s, h12);
  std::tm tm{};
  tm.tm_hour = 13;
  tm.tm_min = 8;
  TEST_ASSERT_EQUAL_STRING("1:08 PM", clock.display(0, &tm).c_str());

  // Density and home layout: stored on the panel state, and a change rebuilds the page.
  TEST_ASSERT_TRUE(f.st.density() == Density::Comfortable);
  TEST_ASSERT_TRUE(f.st.home_layout() == HomeLayout::Classic);
  const uint32_t rev = f.st.revision();
  const auto key = [](uint32_t k, uint32_t v) {
    return cb([k, v](W& w) {
      w.array(3);
      w.uint(p2::kScreen);
      w.uint(k);
      w.uint(v);
    });
  };
  feed(f.s, key(p2::kDensity, 1));
  TEST_ASSERT_TRUE(f.st.density() == Density::Compact);
  TEST_ASSERT_NOT_EQUAL(rev, f.st.revision());
  feed(f.s, key(p2::kHomeLayout, 1));
  TEST_ASSERT_TRUE(f.st.home_layout() == HomeLayout::Split);
  const uint32_t rev2 = f.st.revision();
  feed(f.s, key(p2::kHomeLayout, 1));  // the same value: no rebuild
  TEST_ASSERT_EQUAL(rev2, f.st.revision());
  feed(f.s, key(p2::kDensity, 7));  // unknown: the default
  TEST_ASSERT_TRUE(f.st.density() == Density::Comfortable);
}

static void test_light_popup_for_the_opened_slot() {
  Fixture f;
  f.st.open_detail("popupLight", "#3");
  const std::string m = cb([](W& w) {
    w.array(4);
    w.uint(p2::kPopup);
    w.uint(p2::kPopupLight);
    w.uint(3);
    w.array(10);
    w.text("");
    w.uint(65024);
    w.text("1");
    w.uint(80);
    w.text("disable");
    w.text("disable");
    w.text("Color");
    w.text("Temperature");
    w.text("Brightness");
    w.text("disable");
  });
  feed(f.s, m);
  TEST_ASSERT_TRUE(f.st.ready());
  TEST_ASSERT_TRUE(f.st.light().on);
  TEST_ASSERT_EQUAL(80, f.st.light().brightness);
  TEST_ASSERT_EQUAL(-1, f.st.light().color_temp);
  TEST_ASSERT_EQUAL_STRING("#3", f.st.light().entity.c_str());
}

static void test_doorbell_frames_reassemble_in_order() {
  Fixture f;
  std::string jpeg(20000, '\0');
  for (size_t i = 0; i < jpeg.size(); ++i) jpeg[i] = static_cast<char>(i * 7);
  const auto chunk = [&](uint32_t seq, uint32_t i, uint32_t of, size_t at, size_t len) {
    return cb([&](W& w) {
      w.array(5);
      w.uint(p2::kFrame);
      w.uint(seq);
      w.uint(i);
      w.uint(of);
      w.bytes(u8(jpeg) + at, len);
    });
  };
  TEST_ASSERT_FALSE(feed(f.s, chunk(5, 0, 3, 0, 8192)) & P2Session::kFrameReady);
  TEST_ASSERT_FALSE(feed(f.s, chunk(5, 1, 3, 8192, 8192)) & P2Session::kFrameReady);
  TEST_ASSERT_TRUE(feed(f.s, chunk(5, 2, 3, 16384, jpeg.size() - 16384)) & P2Session::kFrameReady);
  uint32_t seq;
  const uint8_t* p;
  size_t n;
  TEST_ASSERT_TRUE(f.s.take_frame(&seq, &p, &n));
  TEST_ASSERT_EQUAL(5, seq);
  TEST_ASSERT_EQUAL(jpeg.size(), n);
  TEST_ASSERT_EQUAL_MEMORY(jpeg.data(), p, n);
  // A missing chunk drops that frame.
  feed(f.s, chunk(6, 0, 3, 0, 8192));
  TEST_ASSERT_FALSE(feed(f.s, chunk(6, 2, 3, 16384, 100)) & P2Session::kFrameReady);
  TEST_ASSERT_FALSE(f.s.take_frame(&seq, &p, &n));
}

static void test_thermostat_and_screensaver_layouts() {
  PanelState st;
  P2Session s(&st, capture);
  s.on_link(true, 0);
  const std::string thermo = cb([](W& w) {
    w.uint(p2::kThermo);
    w.text("Bedroom AC");
    w.array(0);
    w.array(10);
    w.uint(5);
    w.uint(0x0504);
    w.integer(160);
    w.integer(300);
    w.integer(5);
    w.uint(0);
    w.text("Current");
    w.text("State");
    w.text("Action");
    w.array(2);
    w.array(3);
    w.uint(6);
    w.uint(0x0438);
    w.text("cool");
    w.array(3);
    w.uint(7);
    w.uint(0x0425);
    w.text("off");
  });
  uint32_t h;
  feed(s, layout_msg(3, thermo, &h));
  feed(s, show_msg(3, h));
  feed(s, changes_msg(p2::kState, 3, 1,
                      {txt(5, p2::kValue, "66 °F"), num(5, p2::kHi, 210), num(5, p2::kLo, -1),
                       txt(5, p2::kStateF, "Cooling"), num(6, p2::kActive, 1), num(6, p2::kColor, 1055)}));
  const Thermo& t = st.thermo();
  TEST_ASSERT_TRUE(st.ready());
  TEST_ASSERT_EQUAL_STRING("cardThermo", st.page().c_str());
  TEST_ASSERT_EQUAL_STRING("#5", t.entity.c_str());
  TEST_ASSERT_EQUAL(210, t.target);
  TEST_ASSERT_EQUAL(-1, t.target2);
  TEST_ASSERT_EQUAL(160, t.min);
  TEST_ASSERT_EQUAL(2, t.modes.size());
  TEST_ASSERT_TRUE(t.modes[0].active);
  TEST_ASSERT_FALSE(t.modes[1].active);
  TEST_ASSERT_EQUAL_STRING("off", t.modes[1].mode.c_str());

  const std::string saver = cb([](W& w) {
    w.uint(p2::kScreensaver);
    w.text("");
    w.array(0);
    w.array(2);
    w.array(2);
    w.uint(1);
    w.uint(2);
    w.array(1);
    w.uint(3);
  });
  feed(s, layout_msg(0, saver, &h));
  feed(s, show_msg(0, h));
  feed(s, changes_msg(p2::kState, 0, 1,
                      {txt(1, p2::kValue, "12°"), txt(1, p2::kSub, "Now"), txt(2, p2::kIcon, "Tue"),
                       num(3, p2::kIcon, 0x0598), num(3, p2::kColor, 63488)}));
  TEST_ASSERT_EQUAL_STRING("screensaver", st.page().c_str());
  TEST_ASSERT_EQUAL(2, st.screensaver().weather.size());
  TEST_ASSERT_EQUAL_STRING("12°", st.screensaver().weather[0].value.c_str());
  TEST_ASSERT_EQUAL_STRING("Tue", st.screensaver().weather[1].icon_text.c_str());
  TEST_ASSERT_EQUAL_HEX32(0xF0598, st.screensaver().status_icon[0]);
  TEST_ASSERT_EQUAL(63488, st.screensaver().status_color[0]);
}

// Fuzz the session: mutated layouts, states and deltas must never crash, and a refused message changes nothing.
static void test_photo_page() {
  PanelState st;
  P2Session s(&st, capture);
  s.on_link(true, 0);
  const std::string photo = cb([](W& w) {
    w.uint(p2::kPhoto);
    w.text("");
    w.array(0);
    w.array(5);
    w.uint(2);  // cross-fade
    w.uint(1);  // the time, not the date
    w.uint(1);
    w.uint(2);
    w.uint(3);
  });
  uint32_t h;
  feed(s, layout_msg(4, photo, &h));
  feed(s, show_msg(4, h));
  TEST_ASSERT_EQUAL_STRING("cardPhoto", st.page().c_str());
  TEST_ASSERT_TRUE(st.ready());  // a black page with the clock until its state and its first photo come
  feed(s, changes_msg(p2::kState, 4, 1,
                      {txt(1, p2::kValue, "54°F"), num(1, p2::kIcon, 0x599), txt(2, p2::kValue, "June 2019"),
                       txt(3, p2::kValue, "Testville, Nowhere")}));
  const Photo& p = st.photo();
  TEST_ASSERT_EQUAL(2, p.transition);
  TEST_ASSERT_TRUE(p.show_time);
  TEST_ASSERT_FALSE(p.show_date);
  TEST_ASSERT_EQUAL_STRING("54°F", p.weather.value.c_str());
  TEST_ASSERT_EQUAL_HEX32(0xF0599, p.weather.icon);
  TEST_ASSERT_EQUAL_STRING("June 2019", p.taken.c_str());
  TEST_ASSERT_EQUAL_STRING("Testville, Nowhere", p.place.c_str());
  feed(s, changes_msg(p2::kDelta, 4, 2, {txt(3, p2::kValue, "")}));
  TEST_ASSERT_EQUAL_STRING("", st.photo().place.c_str());
  // An unknown transition is the default dip; a body too short is refused.
  const std::string odd = cb([](W& w) {
    w.uint(p2::kPhoto);
    w.text("");
    w.array(0);
    w.array(5);
    w.uint(9);
    w.uint(3);
    w.uint(1);
    w.uint(2);
    w.uint(3);
  });
  feed(s, layout_msg(5, odd, &h));
  feed(s, show_msg(5, h, 3));
  TEST_ASSERT_EQUAL(1, st.photo().transition);
  const std::string bad = cb([](W& w) {
    w.uint(p2::kPhoto);
    w.text("");
    w.array(0);
    w.array(2);
    w.uint(1);
    w.uint(3);
  });
  const uint32_t refused = s.stats().refused;
  feed(s, layout_msg(6, bad, &h));
  TEST_ASSERT_EQUAL(refused + 1, s.stats().refused);
}

// [40, kind, value] as (kind, value), or (0, 0) for anything else.
std::pair<uint32_t, int32_t> sensor_of(const std::string& m) {
  cbor::Reader r(u8(m), m.size());
  uint32_t n = 0, k = 0, kind = 0;
  int32_t v = 0;
  if (!r.read_array(&n) || n != 3 || !r.read_uint(&k) || k != p2::kSensor || !r.read_uint(&kind) || !r.read_int(&v)) {
    return {0, 0};
  }
  return {kind, v};
}

static void test_sensor_readings_go_while_protocol_2_drives_the_screen() {
  PanelState st;
  P2Session s{&st, capture};
  g_sent.clear();
  // Before the link and before the server takes the screen: kept, not sent.
  s.report_lux(12.345f, 0);
  s.report_backlight(40, 0);
  s.report_rssi(-61, 0);
  TEST_ASSERT_EQUAL(0, g_sent.size());
  s.on_link(true, 0);
  TEST_ASSERT_EQUAL(1, g_sent.size());  // hello only: the server may still release it
  uint32_t hash = 0;
  feed(s, layout_msg(1, grid_body(), &hash), 100);
  // Taken: every reading at once, lux in hundredths.
  TEST_ASSERT_EQUAL(4, g_sent.size());
  TEST_ASSERT_TRUE((sensor_of(g_sent[1]) == std::pair<uint32_t, int32_t>{p2::kSensorLux, 1235}));
  TEST_ASSERT_TRUE((sensor_of(g_sent[2]) == std::pair<uint32_t, int32_t>{p2::kSensorBacklight, 40}));
  TEST_ASSERT_TRUE((sensor_of(g_sent[3]) == std::pair<uint32_t, int32_t>{p2::kSensorRssi, -61}));
  g_sent.clear();
  // The dead bands: lux within 10 %, RSSI within 2 dB, the same backlight: nothing.
  s.report_lux(13.0f, 200);
  s.report_rssi(-63, 40000);
  s.report_backlight(40, 2000);
  TEST_ASSERT_EQUAL(0, g_sent.size());
  s.report_lux(20.0f, 300);
  s.report_backlight(41, 2000);
  s.report_rssi(-70, 40000);
  TEST_ASSERT_EQUAL(3, g_sent.size());
  TEST_ASSERT_TRUE((sensor_of(g_sent[0]) == std::pair<uint32_t, int32_t>{p2::kSensorLux, 2000}));
  TEST_ASSERT_TRUE((sensor_of(g_sent[1]) == std::pair<uint32_t, int32_t>{p2::kSensorBacklight, 41}));
  TEST_ASSERT_TRUE((sensor_of(g_sent[2]) == std::pair<uint32_t, int32_t>{p2::kSensorRssi, -70}));
  g_sent.clear();
  // Not readings: NaN, a negative lux, an RSSI of 0 (not joined).
  s.report_lux(-1.f, 60000);
  s.report_lux(std::nanf(""), 60000);
  s.report_rssi(0, 400000);
  TEST_ASSERT_EQUAL(0, g_sent.size());
  // The link drops: nothing goes; when the server takes the screen again, all of them go again.
  s.on_link(false, 70000);
  s.report_backlight(80, 71000);
  TEST_ASSERT_EQUAL(0, g_sent.size());
  s.on_link(true, 72000);
  feed(s, show_msg(1, hash, 2), 72100);
  int sensors = 0;
  for (const auto& m : g_sent) sensors += sensor_of(m).first != 0;
  TEST_ASSERT_EQUAL(3, sensors);
  // Released to 1.0: nothing more.
  g_sent.clear();
  feed(s, cb([](W& w) {
         w.array(1);
         w.uint(p2::kRelease);
       }), 73000);
  s.report_backlight(10, 80000);
  TEST_ASSERT_EQUAL(0, g_sent.size());
  // Taken again on the same link (switched back to protocol 2): all of them at once again.
  feed(s, show_msg(1, hash, 3), 81000);
  sensors = 0;
  for (const auto& m : g_sent) sensors += sensor_of(m).first != 0;
  TEST_ASSERT_EQUAL(3, sensors);
}

static void test_a_reading_that_comes_later_goes_at_once_and_bounds_hold() {
  PanelState st;
  P2Session s{&st, capture};
  s.on_link(true, 0);
  uint32_t hash = 0;
  feed(s, layout_msg(1, grid_body(), &hash), 100);
  g_sent.clear();
  // The light sensor's first reading lands after the server's first message: it goes at once.
  s.report_lux(200000.f, 500);
  TEST_ASSERT_EQUAL(1, g_sent.size());
  TEST_ASSERT_TRUE((sensor_of(g_sent[0]) == std::pair<uint32_t, int32_t>{p2::kSensorLux, 20000000}));
  g_sent.clear();
  s.report_lux(200001.f, 60000);  // past the sensor's range: not a reading
  s.report_rssi(-128, 600);       // below what Wi-Fi reports
  TEST_ASSERT_EQUAL(0, g_sent.size());
  s.report_rssi(-127, 700);
  s.report_backlight(101, 800);   // clamped
  TEST_ASSERT_EQUAL(2, g_sent.size());
  TEST_ASSERT_TRUE((sensor_of(g_sent[0]) == std::pair<uint32_t, int32_t>{p2::kSensorRssi, -127}));
  TEST_ASSERT_TRUE((sensor_of(g_sent[1]) == std::pair<uint32_t, int32_t>{p2::kSensorBacklight, 100}));
}

static void test_rssi_report_cadence() {
  RssiReport r;
  TEST_ASSERT_TRUE(r.should_publish(-60, 0));
  TEST_ASSERT_FALSE(r.should_publish(-65, 10000));   // moved, but within 30 s
  TEST_ASSERT_FALSE(r.should_publish(-62, 40000));   // jitter
  TEST_ASSERT_TRUE(r.should_publish(-63, 40000));    // 3 dB
  TEST_ASSERT_FALSE(r.should_publish(-63, 300000));
  TEST_ASSERT_TRUE(r.should_publish(-63, 340000));   // 5 min refresh
  r.reset();
  TEST_ASSERT_TRUE(r.should_publish(-63, 340001));   // a new link sends at once
}

static void test_fuzz_session() {
  Fixture f;
  std::mt19937 rng(7);
  const std::string seeds[] = {
      layout_msg(1, grid_body()), layout_msg(2, data_body()), show_msg(1, f.hash),
      changes_msg(p2::kDelta, 1, 2, {txt(3, p2::kValue, "0"), num(3, p2::kColor, 1)}),
      changes_msg(p2::kState, 1, 1, {txt(3, p2::kValue, "1"), txt(4, p2::kIcon, "x")}),
  };
  for (int iter = 0; iter < 50000; ++iter) {
    std::string m = seeds[rng() % 5];
    const int flips = 1 + static_cast<int>(rng() % 3);
    for (int k = 0; k < flips && !m.empty(); ++k) {
      const size_t at = rng() % m.size();
      if (rng() % 4 == 0) {
        m.resize(at);
      } else {
        m[at] = static_cast<char>(rng());
      }
    }
    std::vector<uint8_t> exact(m.begin(), m.end());
    f.s.on_message(exact.data(), exact.size(), 1000 + static_cast<uint32_t>(iter));
  }
  TEST_ASSERT_TRUE(f.s.stats().refused > 0);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_hello_announces_version_caps_and_cache);
  RUN_TEST(test_layout_show_state_builds_the_page);
  RUN_TEST(test_page_waits_for_its_state);
  RUN_TEST(test_unknown_hash_asks_for_the_layout);
  RUN_TEST(test_delta_updates_in_order_and_resyncs_on_a_gap);
  RUN_TEST(test_a_bad_change_applies_nothing);
  RUN_TEST(test_a_layout_with_a_wrong_hash_is_refused);
  RUN_TEST(test_cache_evicts_least_recently_used_within_budget);
  RUN_TEST(test_data_page_redraws_sections_in_place);
  RUN_TEST(test_ui_events_become_protocol_2);
  RUN_TEST(test_falls_back_to_1_0_after_a_minute_down);
  RUN_TEST(test_release_goes_back_to_1_0_at_once);
  RUN_TEST(test_screen_settings_and_clock);
  RUN_TEST(test_light_popup_for_the_opened_slot);
  RUN_TEST(test_doorbell_frames_reassemble_in_order);
  RUN_TEST(test_thermostat_and_screensaver_layouts);
  RUN_TEST(test_photo_page);
  RUN_TEST(test_sensor_readings_go_while_protocol_2_drives_the_screen);
  RUN_TEST(test_a_reading_that_comes_later_goes_at_once_and_bounds_hold);
  RUN_TEST(test_rssi_report_cadence);
  RUN_TEST(test_fuzz_session);
  return UNITY_END();
}
