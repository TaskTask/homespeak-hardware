// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/interaction.h"
#include "core/layout.h"

void setUp() {}
void tearDown() {}

static void test_gate_delivers_on_lit_page() {
  TouchGate g;
  TouchAction a;
  TEST_ASSERT_TRUE(g.sample(true, 255, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::Deliver);
  TEST_ASSERT_TRUE(g.sample(true, 255, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::None);
  TEST_ASSERT_FALSE(g.sample(false, 255, 20, false, &a));
}

static void test_gate_dark_tap_only_wakes() {
  TouchGate g;
  TouchAction a;
  TEST_ASSERT_FALSE(g.sample(true, 0, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::Wake);
  // The screen is bright now, but the same finger stays swallowed until it lifts.
  TEST_ASSERT_FALSE(g.sample(true, 255, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::None);
  TEST_ASSERT_FALSE(g.sample(false, 255, 20, false, &a));
  TEST_ASSERT_TRUE(g.sample(true, 255, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::Deliver);
}

static void test_gate_screensaver_tap_exits_and_is_swallowed() {
  TouchGate g;
  TouchAction a;
  TEST_ASSERT_FALSE(g.sample(true, 25, 20, true, &a));
  TEST_ASSERT_TRUE(a == TouchAction::ExitScreensaver);
  // The card appears under the finger: still swallowed.
  TEST_ASSERT_FALSE(g.sample(true, 255, 20, false, &a));
  TEST_ASSERT_FALSE(g.sample(false, 255, 20, false, &a));
}

static void test_gate_dark_screensaver_wakes_first() {
  TouchGate g;
  TouchAction a;
  g.sample(true, 0, 20, true, &a);
  TEST_ASSERT_TRUE(a == TouchAction::Wake);
  g.sample(false, 25, 20, true, &a);
  g.sample(true, 25, 20, true, &a);
  TEST_ASSERT_TRUE(a == TouchAction::ExitScreensaver);
}

static void test_gate_photo_tap_exits_on_lift() {
  TouchGate g;
  TouchAction a;
  const TouchMode P = TouchMode::Photo;
  TEST_ASSERT_FALSE(g.sample(true, 400, 240, 255, 20, P, &a));
  TEST_ASSERT_TRUE(a == TouchAction::None);  // down: not yet a tap or a swipe
  TEST_ASSERT_FALSE(g.sample(true, 420, 250, 255, 20, P, &a));  // a small wobble
  TEST_ASSERT_TRUE(a == TouchAction::None);
  TEST_ASSERT_FALSE(g.sample(false, 0, 0, 255, 20, P, &a));  // the panel says nothing on lift
  TEST_ASSERT_TRUE(a == TouchAction::ExitScreensaver);
}

static void test_gate_photo_swipes_left_and_right() {
  TouchGate g;
  TouchAction a;
  const TouchMode P = TouchMode::Photo;
  g.sample(true, 600, 240, 255, 20, P, &a);
  g.sample(true, 560, 245, 255, 20, P, &a);
  TEST_ASSERT_TRUE(a == TouchAction::None);
  g.sample(true, 500, 250, 255, 20, P, &a);  // 100 px right to left
  TEST_ASSERT_TRUE(a == TouchAction::SwipeNext);
  g.sample(true, 300, 250, 255, 20, P, &a);  // one swipe per press
  TEST_ASSERT_TRUE(a == TouchAction::None);
  TEST_ASSERT_FALSE(g.sample(false, 0, 0, 255, 20, P, &a));
  TEST_ASSERT_TRUE(a == TouchAction::None);  // and no tap after it: the page stays
  g.sample(true, 200, 240, 255, 20, P, &a);
  g.sample(true, 300, 230, 255, 20, P, &a);
  TEST_ASSERT_TRUE(a == TouchAction::SwipePrev);
  g.sample(false, 0, 0, 255, 20, P, &a);
}

static void test_gate_photo_vertical_drag_is_neither() {
  TouchGate g;
  TouchAction a;
  const TouchMode P = TouchMode::Photo;
  g.sample(true, 400, 100, 255, 20, P, &a);
  g.sample(true, 460, 300, 255, 20, P, &a);  // mostly down: no swipe
  TEST_ASSERT_TRUE(a == TouchAction::None);
  g.sample(false, 0, 0, 255, 20, P, &a);
  TEST_ASSERT_TRUE(a == TouchAction::None);  // moved too far for a tap
}

static void test_gate_dark_photo_page_only_wakes() {
  TouchGate g;
  TouchAction a;
  const TouchMode P = TouchMode::Photo;
  g.sample(true, 600, 240, 0, 20, P, &a);
  TEST_ASSERT_TRUE(a == TouchAction::Wake);
  g.sample(true, 400, 240, 255, 20, P, &a);  // the waking finger moves on: still swallowed, no swipe
  TEST_ASSERT_TRUE(a == TouchAction::None);
  g.sample(false, 0, 0, 255, 20, P, &a);
  TEST_ASSERT_TRUE(a == TouchAction::None);
}

static void test_gate_lit_screen_left_alone_takes_the_first_tap() {
  // A page untouched past the timeout but still visibly lit: the first tap acts.
  TouchGate g;
  TouchAction a;
  TEST_ASSERT_TRUE(g.sample(true, 60, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::Deliver);
  // At the readable floor (a dark room, awake) the screen is visible: deliver.
  g.sample(false, 20, 20, false, &a);
  TEST_ASSERT_TRUE(g.sample(true, 20, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::Deliver);
}

static void test_gate_dark_room_first_tap_only_wakes() {
  // Asleep in a dark room the backlight is off (or easing below the floor): wake only.
  TouchGate g;
  TouchAction a;
  TEST_ASSERT_FALSE(g.sample(true, 0, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::Wake);
  g.sample(false, 20, 20, false, &a);
  TEST_ASSERT_FALSE(g.sample(true, 19, 20, false, &a));
  TEST_ASSERT_TRUE(a == TouchAction::Wake);
}

static void test_gate_lit_screensaver_still_exits() {
  TouchGate g;
  TouchAction a;
  TEST_ASSERT_FALSE(g.sample(true, 200, 20, true, &a));
  TEST_ASSERT_TRUE(a == TouchAction::ExitScreensaver);
}

// Panel y (px) on the 4.3": nav tile ends at 76, the nav touch area at 81, the body starts at 108
// (core/screen.h scales them on the 7": 101 and 135).
static void test_press_filter_dead_band_does_nothing() {
  PressFilter f;
  const int hit = S(kNavHitBottom), body = S(kBodyTop);
  for (int y : {hit, (hit + body) / 2, body - 1}) {
    TEST_ASSERT_FALSE(f.sample(true, y, true, 10000, 0));
    TEST_ASSERT_FALSE(f.sample(true, 200, true, 10010, 0));  // sliding onto a tile: still nothing
    TEST_ASSERT_FALSE(f.sample(false, 200, true, 10020, 0));
  }
}

static void test_press_filter_header_and_body_are_live() {
  PressFilter f;
  for (int y : {0, 40, S(kNavTile.y + kNavTile.h), S(kNavHitBottom) - 1}) {  // the nav tile, its bottom edge, just under it
    TEST_ASSERT_TRUE(f.sample(true, y, true, 10000, 0));
    f.sample(false, y, true, 10010, 0);
  }
  for (int y : {S(kBodyTop), 200, kDisplayHeight - 1}) {
    TEST_ASSERT_TRUE(f.sample(true, y, true, 10000, 0));
    f.sample(false, y, true, 10010, 0);
  }
}

static void test_press_filter_no_dead_band_without_a_header() {
  PressFilter f;  // home and the screensaver have no title bar
  TEST_ASSERT_TRUE(f.sample(true, 95, false, 10000, 0));
}

static void test_press_filter_settle_after_a_new_screen() {
  PressFilter f;
  // A double tap on home: the second tap lands on the new page's tile 150 ms after it appeared.
  TEST_ASSERT_FALSE(f.sample(true, 200, true, 1150, 1000));
  TEST_ASSERT_FALSE(f.sample(true, 200, true, 1400, 1000));  // held: still swallowed
  f.sample(false, 200, true, 1410, 1000);
  TEST_ASSERT_TRUE(f.sample(true, 200, true, 1300, 1000));  // 300 ms on: a real tap
  f.sample(false, 200, true, 1310, 1000);
  // The header stays live: back out of a page at once.
  TEST_ASSERT_TRUE(f.sample(true, 40, true, 1010, 1000));
}

static void test_sleep_timer() {
  SleepTimer t;
  t.set_timeout_s(60);
  t.on_page("cardGrid", 1000);
  TEST_ASSERT_FALSE(t.due(30000));
  t.on_touch(30000);
  TEST_ASSERT_FALSE(t.due(80000));
  TEST_ASSERT_TRUE(t.due(90000));
  TEST_ASSERT_FALSE(t.due(95000));  // once
  t.on_touch(96000);
  TEST_ASSERT_TRUE(t.due(156000));
}

static void test_sleep_timer_not_on_screensaver_or_disabled() {
  SleepTimer t;
  t.set_timeout_s(10);
  t.on_page("screensaver", 0);
  TEST_ASSERT_FALSE(t.due(60000));
  t.on_page("pageStartup", 0);
  TEST_ASSERT_FALSE(t.due(60000));
  t.on_page("cardDoorbell", 0);  // closes on its own timeout, not the add-on's sleepTimeout
  TEST_ASSERT_FALSE(t.due(60000));
  t.set_timeout_s(0);
  t.on_page("cardGrid", 0);
  TEST_ASSERT_FALSE(t.due(600000));
}

static void test_sleep_timer_page_change_restarts() {
  SleepTimer t;
  t.set_timeout_s(10);
  t.on_page("cardGrid", 0);
  t.on_page("cardEntities", 9000);
  TEST_ASSERT_FALSE(t.due(12000));
  TEST_ASSERT_TRUE(t.due(19000));
}

static void test_setpoint_debounce() {
  SetpointDebounce d;
  int v = 0;
  d.press(700, 0);
  d.press(710, 1000);
  TEST_ASSERT_FALSE(d.due(2000, &v));
  TEST_ASSERT_TRUE(d.due(2500, &v));
  TEST_ASSERT_EQUAL(710, v);
  TEST_ASSERT_FALSE(d.due(5000, &v));
  TEST_ASSERT_FALSE(d.pending());
}

static void test_step_setpoint_clamps() {
  TEST_ASSERT_EQUAL(620, step_setpoint(610, 10, 610, 880, +1));
  TEST_ASSERT_EQUAL(610, step_setpoint(610, 10, 610, 880, -1));
  TEST_ASSERT_EQUAL(880, step_setpoint(875, 10, 610, 880, +1));
  TEST_ASSERT_EQUAL(455, step_setpoint(450, 5, 450, 950, +1));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_gate_delivers_on_lit_page);
  RUN_TEST(test_gate_dark_tap_only_wakes);
  RUN_TEST(test_gate_screensaver_tap_exits_and_is_swallowed);
  RUN_TEST(test_gate_dark_screensaver_wakes_first);
  RUN_TEST(test_gate_photo_tap_exits_on_lift);
  RUN_TEST(test_gate_photo_swipes_left_and_right);
  RUN_TEST(test_gate_photo_vertical_drag_is_neither);
  RUN_TEST(test_gate_dark_photo_page_only_wakes);
  RUN_TEST(test_gate_lit_screen_left_alone_takes_the_first_tap);
  RUN_TEST(test_gate_dark_room_first_tap_only_wakes);
  RUN_TEST(test_gate_lit_screensaver_still_exits);
  RUN_TEST(test_press_filter_dead_band_does_nothing);
  RUN_TEST(test_press_filter_header_and_body_are_live);
  RUN_TEST(test_press_filter_no_dead_band_without_a_header);
  RUN_TEST(test_press_filter_settle_after_a_new_screen);
  RUN_TEST(test_sleep_timer);
  RUN_TEST(test_sleep_timer_not_on_screensaver_or_disabled);
  RUN_TEST(test_sleep_timer_page_change_restarts);
  RUN_TEST(test_setpoint_debounce);
  RUN_TEST(test_step_setpoint_clamps);
  return UNITY_END();
}
