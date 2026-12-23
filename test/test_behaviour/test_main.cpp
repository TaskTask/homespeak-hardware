// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <ctime>
#include <optional>

#include "core/brightness.h"
#include "core/clock_source.h"
#include "core/interaction.h"
#include "core/panel_blank.h"
#include "core/outbox.h"
#include "core/wake_guard.h"

void setUp() {}
void tearDown() {}

namespace {
constexpr float kDt = 0.25f;
uint8_t settle(Brightness& b, std::optional<float> lux, uint8_t ceiling, bool ss = false, bool awake = false) {
  uint8_t d = 0;
  for (int i = 0; i < 200; ++i) d = b.update(lux, ceiling, ss, awake, kDt);
  return d;
}
uint8_t pct(uint8_t p) { return static_cast<uint8_t>((p * 255 + 50) / 100); }
}  // namespace

static void test_dark_is_zero() {
  Brightness b;
  TEST_ASSERT_EQUAL_UINT8(0, settle(b, 0.1f, 100, true));
  TEST_ASSERT_TRUE(b.is_dark());
}

static void test_awake_override_in_dark() {
  Brightness b;
  BrightnessCfg cfg;
  const uint8_t d = settle(b, 0.1f, 100, true, true);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT8(pct(cfg.min_readable_pct), d);
}

static void test_hysteresis_holds_state() {
  Brightness b;
  settle(b, 0.4f, 100);  // dark, after the delay
  for (float lux : {0.4f, 1.0f, 0.8f, 1.0f}) {
    b.update(lux, 100, false, false, kDt);
    TEST_ASSERT_TRUE(b.is_dark());
  }
  b.update(1.6f, 100, false, false, kDt);
  TEST_ASSERT_FALSE(b.is_dark());
  b.update(1.0f, 100, false, false, kDt);
  TEST_ASSERT_FALSE(b.is_dark());
}

static void test_ceiling_caps() {
  Brightness b;
  TEST_ASSERT_LESS_OR_EQUAL_UINT8(pct(40), settle(b, 10000.f, 40));
  TEST_ASSERT_GREATER_OR_EQUAL_UINT8(pct(40) - 2, settle(b, 10000.f, 40));
}

static void test_no_lux_uses_addon_value() {
  Brightness b;
  const uint8_t d = settle(b, std::nullopt, 70);
  TEST_ASSERT_UINT8_WITHIN(2, pct(70), d);
  TEST_ASSERT_FALSE(b.is_dark());
}

// The add-on can set a sleep brightness of 0; a woken screen must still be readable, or
// the next tap would be swallowed again and the screensaver could never be left.
static void test_awake_without_lux_is_readable_under_zero_ceiling() {
  Brightness b;
  TEST_ASSERT_EQUAL_UINT8(0, b.update(std::nullopt, 0, true, false, 0.05f));
  const uint8_t d = b.update(std::nullopt, 0, true, true, 0.05f);
  TEST_ASSERT_TRUE(d >= b.readable_duty());
}

static void test_smoothing_no_jump() {
  Brightness b;
  const uint8_t start = settle(b, std::nullopt, 100);
  TEST_ASSERT_UINT8_WITHIN(2, 255, start);
  const uint8_t next = b.update(std::nullopt, 20, false, false, 0.05f);
  TEST_ASSERT_TRUE(start - next < 26);  // < 10% of 255
}

static void test_curve_monotonic_between_readable_and_ceiling() {
  Brightness b;
  BrightnessCfg cfg;
  const uint8_t lo = settle(b, 2.0f, 100);
  const uint8_t mid = settle(b, 30.f, 100);
  const uint8_t hi = settle(b, 300.f, 100);
  TEST_ASSERT_GREATER_OR_EQUAL_UINT8(pct(cfg.min_readable_pct), lo);
  TEST_ASSERT_TRUE(lo < mid && mid < hi);
  TEST_ASSERT_UINT8_WITHIN(2, 255, hi);
}

// Power-on: the panel starts at the readable floor (8%) or lower, never at the ceiling.
static void test_start_duty_is_low() {
  Brightness b;
  TEST_ASSERT_TRUE(b.start_duty() <= b.readable_duty());
  TEST_ASSERT_TRUE(b.start_duty() <= pct(8));
  TEST_ASSERT_TRUE(b.start_duty() > 0);
}

// A present sensor that has not read yet (auto-gain settling): the backlight stays OFF, whatever the ceiling.
static void test_awaiting_lux_holds_at_start() {
  Brightness b;
  b.await_first_lux();
  TEST_ASSERT_EQUAL_UINT8(0, b.start_duty());
  for (int i = 0; i < 100; ++i) {  // 4 s of 40 ms passes, under the 5 s timeout
    TEST_ASSERT_EQUAL_UINT8(0, b.update(std::nullopt, 100, false, false, 0.04f));
    TEST_ASSERT_EQUAL_UINT8(0, b.update(std::nullopt, 100, true, false, 0.0f));
  }
  TEST_ASSERT_TRUE(b.awaiting_lux());
}

// Boot in a dark room: from power-on to the first reading and long after it, the backlight is never on.
static void test_boot_in_a_dark_room_never_lights() {
  for (const float lux : {0.0f, 0.05f, 0.3f, 0.49f}) {
    Brightness b;
    b.await_first_lux();
    TEST_ASSERT_EQUAL_UINT8(0, b.start_duty());
    for (int i = 0; i < 30; ++i) TEST_ASSERT_EQUAL_UINT8(0, b.update(std::nullopt, 100, false, false, 0.04f));
    for (int i = 0; i < 3000; ++i) TEST_ASSERT_EQUAL_UINT8(0, b.update(lux, 100, i % 2 == 0, false, 0.02f));
    TEST_ASSERT_TRUE(b.is_dark());
  }
}

// Boot in a dim room (between dark and lit): the readable floor, never more.
static void test_boot_in_a_dim_room_is_the_floor() {
  Brightness b;
  b.await_first_lux();
  for (int i = 0; i < 30; ++i) b.update(std::nullopt, 100, false, false, 0.04f);
  for (int i = 0; i < 2000; ++i) TEST_ASSERT_TRUE(b.update(1.0f, 100, false, false, 0.02f) <= b.readable_duty());
}

// A tap before the first reading lights the readable floor only.
static void test_tap_while_awaiting_lights_the_floor_only() {
  Brightness b;
  b.await_first_lux();
  TEST_ASSERT_EQUAL_UINT8(b.readable_duty(), b.update(std::nullopt, 100, false, true, 0.04f));
  TEST_ASSERT_EQUAL_UINT8(0, b.update(std::nullopt, 100, false, false, 0.04f));  // let go: off again
}

// A sensor that was found but never reads: after the timeout the readable floor, never the ceiling.
static void test_sensor_never_reads_falls_back_dim() {
  Brightness b;
  b.await_first_lux();
  uint8_t top = 0;
  for (int i = 0; i < 3000; ++i) {
    const uint8_t d = b.update(std::nullopt, 100, false, false, 0.02f);
    top = d > top ? d : top;
  }
  TEST_ASSERT_FALSE(b.awaiting_lux());
  TEST_ASSERT_EQUAL_UINT8(b.readable_duty(), top);
  // Awake (a tap, the setup screen): still the floor. Under a sleeping ceiling of 0: off.
  TEST_ASSERT_EQUAL_UINT8(b.readable_duty(), settle(b, std::nullopt, 100, false, true));
  TEST_ASSERT_EQUAL_UINT8(0, settle(b, std::nullopt, 0, true, false));
}

// A sensor that drops out at night keeps the room dark; one that drops out in a lit room dims to the floor.
static void test_sensor_dropout_keeps_dark_and_dims_when_lit() {
  Brightness b;
  b.await_first_lux();
  TEST_ASSERT_EQUAL_UINT8(0, b.update(0.1f, 100, false, false, 0.04f));
  for (int i = 0; i < 3000; ++i) TEST_ASSERT_EQUAL_UINT8(0, b.update(std::nullopt, 100, false, false, 0.02f));
  TEST_ASSERT_TRUE(b.is_dark());
  TEST_ASSERT_EQUAL_UINT8(b.readable_duty(), settle(b, std::nullopt, 100, false, true));  // a tap: readable
  Brightness lit;
  lit.await_first_lux();
  TEST_ASSERT_UINT8_WITHIN(3, 255, settle(lit, 500.f, 100));
  TEST_ASSERT_UINT8_WITHIN(1, lit.readable_duty(), settle(lit, std::nullopt, 100));
}

// First reading dark: straight to off, never via the ceiling.
static void test_first_lux_dark_goes_off() {
  Brightness b;
  b.await_first_lux();
  for (int i = 0; i < 25; ++i) b.update(std::nullopt, 100, false, false, 0.04f);
  TEST_ASSERT_EQUAL_UINT8(0, b.update(0.05f, 100, false, false, 0.04f));
  TEST_ASSERT_FALSE(b.awaiting_lux());
}

// First reading lit: ease up from the start level to the curve level, never above it.
static void test_first_lux_lit_eases_up_to_curve() {
  Brightness b;
  b.await_first_lux();
  b.update(std::nullopt, 100, false, false, 0.04f);
  Brightness ref;
  const uint8_t curve = settle(ref, 30.f, 100);
  uint8_t prev = b.start_duty();
  TEST_ASSERT_EQUAL_UINT8(0, prev);
  const uint8_t first = b.update(30.f, 100, false, false, 0.04f);
  TEST_ASSERT_EQUAL_UINT8(b.readable_duty(), first);  // off to the readable floor, then eases up
  prev = first;
  for (int i = 0; i < 400; ++i) {
    const uint8_t d = b.update(30.f, 100, false, false, 0.04f);
    TEST_ASSERT_TRUE(d >= prev && d <= curve);
    prev = d;
  }
  TEST_ASSERT_UINT8_WITHIN(2, curve, prev);
}

// A present sensor with no reading in 5 s: off until then, then the readable floor (dim over bright).
static void test_first_lux_timeout_falls_back_to_the_floor() {
  Brightness b;
  b.await_first_lux();
  for (int i = 0; i < 123; ++i) b.update(std::nullopt, 100, false, false, 0.04f);
  TEST_ASSERT_EQUAL_UINT8(0, b.update(std::nullopt, 100, false, false, 0.04f));  // 4.96 s
  TEST_ASSERT_TRUE(b.awaiting_lux());
  const uint8_t d = b.update(std::nullopt, 100, false, false, 0.08f);  // 5.04 s: timed out
  TEST_ASSERT_FALSE(b.awaiting_lux());
  TEST_ASSERT_EQUAL_UINT8(b.readable_duty(), d);
  TEST_ASSERT_EQUAL_UINT8(b.readable_duty(), settle(b, std::nullopt, 100));
}

// No sensor: start low and ease up to the ceiling instead of snapping to it.
static void test_no_sensor_eases_up_from_start() {
  Brightness b;
  const uint8_t first = b.update(std::nullopt, 100, false, false, 0.02f);
  TEST_ASSERT_TRUE(first < pct(10));
  uint8_t prev = first;
  for (int i = 0; i < 50; ++i) {
    const uint8_t d = b.update(std::nullopt, 100, false, false, 0.02f);
    TEST_ASSERT_TRUE(d >= prev && d - prev < 10);
    prev = d;
  }
  TEST_ASSERT_UINT8_WITHIN(2, 255, settle(b, std::nullopt, 100));
}

// A tap while waiting for the sensor is readable at once (the readable floor).
static void test_tap_while_awaiting_is_readable() {
  Brightness b;
  b.await_first_lux();
  TEST_ASSERT_TRUE(b.update(std::nullopt, 0, true, true, 0.04f) >= b.readable_duty());
  // Then a dark first reading while awake keeps it readable instead of going off.
  TEST_ASSERT_TRUE(b.update(0.05f, 0, true, true, 0.04f) >= b.readable_duty());
}

static void test_wake_guard() {
  WakeGuard g;
  TEST_ASSERT_FALSE(g.on_touch_down(0, 20));
  TEST_ASSERT_FALSE(g.on_touch_down(10, 20));
  TEST_ASSERT_TRUE(g.on_touch_down(20, 20));
  TEST_ASSERT_TRUE(g.on_touch_down(255, 20));
}

static void test_clock_fallback() {
  ClockSource c;
  c.on_addon_time("22:15", 0);
  std::tm tm{};
  tm.tm_hour = 3;
  tm.tm_min = 7;
  TEST_ASSERT_EQUAL_STRING("22:15", c.display(60000, &tm).c_str());
  TEST_ASSERT_EQUAL_STRING("03:07", c.display(130000, &tm).c_str());
  TEST_ASSERT_EQUAL_STRING("22:15", c.display(130000, nullptr).c_str());
}

static void test_clock_without_addon_uses_local() {
  ClockSource c;
  std::tm tm{};
  tm.tm_hour = 23;
  tm.tm_min = 59;
  TEST_ASSERT_EQUAL_STRING("23:59", c.display(1000, &tm).c_str());
  TEST_ASSERT_EQUAL_STRING("", c.display(1000, nullptr).c_str());
}

static void test_clock_fallback_follows_addon_12h() {
  ClockSource c;
  c.on_addon_time("1:08 PM", 0);
  std::tm tm{};
  tm.tm_hour = 0;
  tm.tm_min = 5;
  TEST_ASSERT_EQUAL_STRING("12:05 AM", c.display(130000, &tm).c_str());
  tm.tm_hour = 13;
  TEST_ASSERT_EQUAL_STRING("1:05 PM", c.display(130000, &tm).c_str());
  tm.tm_hour = 12;
  TEST_ASSERT_EQUAL_STRING("12:05 PM", c.display(130000, &tm).c_str());
}

static void test_split_ampm() {
  std::string m, x;
  split_ampm("1:08 PM", &m, &x);
  TEST_ASSERT_EQUAL_STRING("1:08", m.c_str());
  TEST_ASSERT_EQUAL_STRING("PM", x.c_str());
  split_ampm("11:59am", &m, &x);
  TEST_ASSERT_EQUAL_STRING("11:59", m.c_str());
  TEST_ASSERT_EQUAL_STRING("AM", x.c_str());
  split_ampm("13:08", &m, &x);
  TEST_ASSERT_EQUAL_STRING("13:08", m.c_str());
  TEST_ASSERT_EQUAL_STRING("", x.c_str());
  split_ampm("", &m, &x);
  TEST_ASSERT_EQUAL_STRING("", m.c_str());
}

static void test_outbox_drops_when_disconnected() {
  Outbox o;
  o.set_connected(false);
  TEST_ASSERT_FALSE(o.send("event,buttonPress2,iid.1,OnOff,1"));
  o.set_connected(true);
  TEST_ASSERT_TRUE(o.drain().empty());
  TEST_ASSERT_TRUE(o.send("e2"));
  auto d = o.drain();
  TEST_ASSERT_EQUAL(1, d.size());
  TEST_ASSERT_TRUE(o.drain().empty());
}

static void test_outbox_disconnect_drops_pending() {
  Outbox o;
  o.set_connected(true);
  o.send("e1");
  o.set_connected(false);
  o.set_connected(true);
  TEST_ASSERT_TRUE(o.drain().empty());
}

// The panel blanks only once the backlight is off for a dark room, never while lit.
static void test_blank_after_dark_fade() {
  PanelBlank pb;
  TEST_ASSERT_EQUAL(PanelBlank::Step::None, pb.on_duty(40, true, true));   // still fading down
  TEST_ASSERT_EQUAL(PanelBlank::Step::None, pb.on_duty(0, false, true));   // off, but not for the dark
  TEST_ASSERT_EQUAL(PanelBlank::Step::None, pb.on_duty(0, true, false));   // setup / boot screens
  TEST_ASSERT_FALSE(pb.blanked());
  TEST_ASSERT_EQUAL(PanelBlank::Step::Blank, pb.on_duty(0, true, true));
  TEST_ASSERT_TRUE(pb.blanked());
  TEST_ASSERT_EQUAL(PanelBlank::Step::None, pb.on_duty(0, true, true));    // stays, once
}

// Any duty above 0 unblanks first (the caller renders the page before applying it).
static void test_unblank_before_light() {
  PanelBlank pb;
  pb.on_duty(0, true, true);
  TEST_ASSERT_EQUAL(PanelBlank::Step::Unblank, pb.on_duty(1, true, true));
  TEST_ASSERT_FALSE(pb.blanked());
  pb.on_duty(0, true, true);
  TEST_ASSERT_EQUAL(PanelBlank::Step::Unblank, pb.on_duty(0, true, false));  // leaving the panel UI
}

// End to end: a dark room fades to off and blanks; a tap is swallowed as a wake, the panel
// unblanks on the very update that lights it, and the lit panel is never blank.
static void test_dark_tap_wakes_without_press() {
  Brightness b;
  PanelBlank pb;
  TouchGate gate;
  uint8_t duty = 200;
  bool blanked_seen = false;
  for (int i = 0; i < 200; ++i) {
    duty = b.update(0.1f, 100, true, false, kDt);
    if (pb.on_duty(duty, b.is_dark(), true) == PanelBlank::Step::Blank) blanked_seen = true;
    TEST_ASSERT_TRUE(!pb.blanked() || duty == 0);
  }
  TEST_ASSERT_TRUE(blanked_seen);
  TEST_ASSERT_TRUE(pb.blanked());
  TEST_ASSERT_EQUAL_UINT8(0, duty);

  TouchAction act = TouchAction::None;
  TEST_ASSERT_FALSE(gate.sample(true, duty, b.readable_duty(), false, &act));  // touch-down in the dark
  TEST_ASSERT_EQUAL(TouchAction::Wake, act);

  const uint8_t lit = b.update(0.1f, 100, true, true, kDt);  // the wake keeps it awake
  TEST_ASSERT_TRUE(lit >= b.readable_duty());
  TEST_ASSERT_EQUAL(PanelBlank::Step::Unblank, pb.on_duty(lit, b.is_dark(), true));
  TEST_ASSERT_FALSE(gate.sample(true, lit, b.readable_duty(), false, &act));  // still the same, swallowed touch
  TEST_ASSERT_FALSE(gate.sample(false, lit, b.readable_duty(), false, &act));
  TEST_ASSERT_TRUE(gate.sample(true, lit, b.readable_duty(), false, &act));   // the next tap presses
  TEST_ASSERT_EQUAL(TouchAction::Deliver, act);
}

// The room getting lit unblanks too, before the backlight rises.
static void test_room_lit_unblanks() {
  Brightness b;
  PanelBlank pb;
  const uint8_t off = settle(b, 0.1f, 100);
  pb.on_duty(off, b.is_dark(), true);
  TEST_ASSERT_TRUE(pb.blanked());
  const uint8_t d = b.update(50.f, 100, false, false, kDt);
  TEST_ASSERT_TRUE(d > 0);
  TEST_ASSERT_EQUAL(PanelBlank::Step::Unblank, pb.on_duty(d, b.is_dark(), true));
}

// The boot hold (awaiting the first lux reading) never reaches 0, so it never blanks.
static void test_boot_hold_never_blanks() {
  Brightness b;
  PanelBlank pb;
  b.await_first_lux();
  for (int i = 0; i < 10; ++i) {
    const uint8_t d = b.update(std::nullopt, 0, true, false, 0.1f);
    TEST_ASSERT_EQUAL(PanelBlank::Step::None, pb.on_duty(d, b.is_dark(), true));
  }
}

// A shadow dips the light below dark_on for 2 s: the screen dims toward the floor but stays lit.
static void test_short_dip_does_not_blank() {
  Brightness b;
  PanelBlank pb;
  settle(b, 5.f, 75);
  for (int i = 0; i < 100; ++i) {  // 2 s of 20 ms passes at 0.1 lx
    const uint8_t d = b.update(0.1f, 75, false, false, 0.02f);
    TEST_ASSERT_FALSE(b.is_dark());
    TEST_ASSERT_TRUE(d > 0);
    TEST_ASSERT_EQUAL(PanelBlank::Step::None, pb.on_duty(d, b.is_dark(), true));
  }
  const uint8_t back = settle(b, 5.f, 75);  // the light returns
  TEST_ASSERT_FALSE(b.is_dark());
  TEST_ASSERT_TRUE(back > b.readable_duty());
}

// Below dark_on for the whole 5 s: dark, the backlight goes off and the panel blanks.
static void test_five_seconds_below_goes_dark() {
  Brightness b;
  PanelBlank pb;
  settle(b, 5.f, 75);
  for (int i = 0; i < 245; ++i) {  // 4.9 s: not yet
    b.update(0.1f, 75, false, false, 0.02f);
    TEST_ASSERT_FALSE(b.is_dark());
  }
  for (int i = 0; i < 10; ++i) b.update(0.1f, 75, false, false, 0.02f);  // past 5 s
  TEST_ASSERT_TRUE(b.is_dark());
  bool blanked = false;
  uint8_t d = 255;
  for (int i = 0; i < 100; ++i) {
    d = b.update(0.1f, 75, false, false, 0.02f);
    if (pb.on_duty(d, b.is_dark(), true) == PanelBlank::Step::Blank) blanked = true;
  }
  TEST_ASSERT_EQUAL_UINT8(0, d);
  TEST_ASSERT_TRUE(blanked);
}

// Light back above dark_on during the wait cancels it; the next dip waits the full 5 s again.
static void test_light_returning_cancels_the_wait() {
  Brightness b;
  settle(b, 5.f, 75);
  for (int i = 0; i < 200; ++i) b.update(0.1f, 75, false, false, 0.02f);  // 4 s below
  b.update(0.6f, 75, false, false, 0.02f);  // one reading above dark_on (still under dark_off)
  TEST_ASSERT_FALSE(b.is_dark());
  for (int i = 0; i < 200; ++i) {  // another 4 s below: 8 s in all, but not 5 s in a row
    b.update(0.1f, 75, false, false, 0.02f);
    TEST_ASSERT_FALSE(b.is_dark());
  }
  for (int i = 0; i < 60; ++i) b.update(0.1f, 75, false, false, 0.02f);
  TEST_ASSERT_TRUE(b.is_dark());
}

// Waking stays immediate: the first reading above dark_off ends the dark and the light rises.
static void test_wake_on_light_is_immediate() {
  Brightness b;
  TEST_ASSERT_EQUAL_UINT8(0, settle(b, 0.1f, 75));
  const uint8_t d = b.update(2.f, 75, false, false, 0.02f);
  TEST_ASSERT_FALSE(b.is_dark());
  TEST_ASSERT_TRUE(d >= b.readable_duty());
}

// Tap-to-wake in the dark after the delay: the tap is swallowed, the panel lights to the floor
// at once, and once the wake ends it goes straight back off (no second 5 s wait).
static void test_tap_wake_after_delay() {
  Brightness b;
  PanelBlank pb;
  TouchGate gate;
  uint8_t duty = 0;
  for (int i = 0; i < 1000; ++i) {
    duty = b.update(0.1f, 75, true, false, 0.02f);
    pb.on_duty(duty, b.is_dark(), true);
  }
  TEST_ASSERT_TRUE(b.is_dark());
  TEST_ASSERT_TRUE(pb.blanked());
  TouchAction act = TouchAction::None;
  TEST_ASSERT_FALSE(gate.sample(true, duty, b.readable_duty(), false, &act));
  TEST_ASSERT_EQUAL(TouchAction::Wake, act);
  for (int i = 0; i < 1500; ++i) {  // ~30 s awake
    const uint8_t lit = b.update(0.1f, 75, true, true, 0.02f);
    TEST_ASSERT_TRUE(lit >= b.readable_duty());
    if (i == 0) TEST_ASSERT_EQUAL(PanelBlank::Step::Unblank, pb.on_duty(lit, b.is_dark(), true));
  }
  TEST_ASSERT_EQUAL_UINT8(0, b.update(0.1f, 75, true, false, 0.02f));
  TEST_ASSERT_TRUE(b.is_dark());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_dark_is_zero);
  RUN_TEST(test_awake_override_in_dark);
  RUN_TEST(test_hysteresis_holds_state);
  RUN_TEST(test_ceiling_caps);
  RUN_TEST(test_no_lux_uses_addon_value);
  RUN_TEST(test_smoothing_no_jump);
  RUN_TEST(test_curve_monotonic_between_readable_and_ceiling);
  RUN_TEST(test_start_duty_is_low);
  RUN_TEST(test_awaiting_lux_holds_at_start);
  RUN_TEST(test_boot_in_a_dark_room_never_lights);
  RUN_TEST(test_boot_in_a_dim_room_is_the_floor);
  RUN_TEST(test_tap_while_awaiting_lights_the_floor_only);
  RUN_TEST(test_sensor_never_reads_falls_back_dim);
  RUN_TEST(test_sensor_dropout_keeps_dark_and_dims_when_lit);
  RUN_TEST(test_first_lux_dark_goes_off);
  RUN_TEST(test_first_lux_lit_eases_up_to_curve);
  RUN_TEST(test_first_lux_timeout_falls_back_to_the_floor);
  RUN_TEST(test_no_sensor_eases_up_from_start);
  RUN_TEST(test_tap_while_awaiting_is_readable);
  RUN_TEST(test_wake_guard);
  RUN_TEST(test_clock_fallback);
  RUN_TEST(test_clock_without_addon_uses_local);
  RUN_TEST(test_clock_fallback_follows_addon_12h);
  RUN_TEST(test_split_ampm);
  RUN_TEST(test_awake_without_lux_is_readable_under_zero_ceiling);
  RUN_TEST(test_outbox_drops_when_disconnected);
  RUN_TEST(test_outbox_disconnect_drops_pending);
  RUN_TEST(test_blank_after_dark_fade);
  RUN_TEST(test_unblank_before_light);
  RUN_TEST(test_dark_tap_wakes_without_press);
  RUN_TEST(test_room_lit_unblanks);
  RUN_TEST(test_boot_hold_never_blanks);
  RUN_TEST(test_short_dip_does_not_blank);
  RUN_TEST(test_five_seconds_below_goes_dark);
  RUN_TEST(test_light_returning_cancels_the_wait);
  RUN_TEST(test_wake_on_light_is_immediate);
  RUN_TEST(test_tap_wake_after_delay);
  return UNITY_END();
}
