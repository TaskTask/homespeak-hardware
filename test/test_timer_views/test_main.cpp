// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The built-in timer screens' model (core/timer_views): what shows when, cancel's second tap, missed rings.
#include <unity.h>

#include "core/timer_views.h"

void setUp() {}
void tearDown() {}

namespace {

// A screen linked to Homespeak at server time 1000000.0 (local ms 0).
VoiceState linked() {
  VoiceState v;
  v.set_link(true, 0);
  v.apply(R"({"t":"hello","server_time":1000000.0})", 0);
  return v;
}

const char* kTwo = R"({"t":"timers","list":[)"
                   R"({"id":"p","kind":"timer","label":"pasta","name":"pasta timer","duration_s":600,"ends_at":1000600.0,"ringing":false},)"
                   R"({"id":"t","kind":"timer","label":"tea","name":"tea timer","duration_s":120,"ends_at":1000120.0,"ringing":false}]})";

}  // namespace

static void test_running_keeps_the_order_set_and_leaves_out_alarms() {
  VoiceState v = linked();
  v.apply(R"({"t":"timers","list":[)"
          R"({"id":"p","kind":"timer","name":"pasta timer","ends_at":1000600.0},)"
          R"({"id":"a","kind":"alarm","name":"6:30 AM alarm","ends_at":1030000.0},)"
          R"({"id":"t","kind":"timer","name":"tea timer","ends_at":1000120.0}]})", 0);
  const auto run = TimerViews::running(v);
  TEST_ASSERT_EQUAL(2, run.size());
  TEST_ASSERT_EQUAL_STRING("p", run[0]->id.c_str());  // pasta was set first and ends last: still first
  TEST_ASSERT_EQUAL_STRING("t", run[1]->id.c_str());
}

static void test_chip_tap_opens_for_15_s_and_minimise_closes() {
  VoiceState v = linked();
  v.apply(kTwo, 0);
  TimerViews tv;
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 0, false, false, false)));
  tv.open("t", 1000);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 1000, false, false, false)));
  TEST_ASSERT_EQUAL_STRING("t", tv.focus(1000).c_str());
  tv.touch(10000);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 24000, false, false, false)));
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 25000, false, false, false)));
  tv.open("", 30000);
  tv.minimise(31000);
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 31000, false, false, false)));
}

static void test_idle_shows_the_timers_until_minimised_then_again_after_leaving_idle() {
  VoiceState v = linked();
  v.apply(kTwo, 0);
  TimerViews tv;
  tv.set_idle(true);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 100000, true, false, false)));  // no timeout
  tv.minimise(100000);
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 100000, true, false, false)));
  tv.set_idle(false);
  tv.set_idle(true);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 200000, true, false, false)));
  v.apply(R"({"t":"timers","list":[]})", 200000);
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 200000, true, false, false)));  // the photos again
}

static void test_cancel_needs_a_second_tap_within_3_s() {
  TimerViews tv;
  TEST_ASSERT_FALSE(tv.cancel_tap("p", 1000));
  TEST_ASSERT_EQUAL_STRING("p", tv.armed(1500).c_str());
  TEST_ASSERT_TRUE(tv.cancel_tap("p", 2500));
  TEST_ASSERT_EQUAL_STRING("", tv.armed(2600).c_str());
  TEST_ASSERT_FALSE(tv.cancel_tap("p", 10000));
  TEST_ASSERT_FALSE(tv.cancel_tap("p", 13500));  // too late: armed again, not confirmed
  TEST_ASSERT_FALSE(tv.cancel_tap("t", 14000));  // another timer: arms that one
  TEST_ASSERT_EQUAL_STRING("t", tv.armed(14000).c_str());
}

static void test_own_ring_takes_over_even_in_the_dark_and_wakes() {
  VoiceState v = linked();
  v.apply(R"({"t":"timers","list":[{"id":"t","kind":"timer","name":"tea timer","ends_at":1000120.0,"ringing":true}]})", 0);
  TimerViews tv;
  TEST_ASSERT_EQUAL(int(TimerScreen::Ringing), int(tv.screen(v, 0, false, true, false)));
  TEST_ASSERT_TRUE(tv.wakes(v, 0, false, true, false));
  const auto rs = TimerViews::rings(v);  // no `rings` from this server: its own ringing timers
  TEST_ASSERT_EQUAL(1, rs.size());
  TEST_ASSERT_TRUE(rs[0].own);
}

static void test_another_devices_ring_waits_in_the_dark_until_tapped() {
  VoiceState v = linked();
  v.apply(R"({"t":"rings","list":[{"id":"k","kind":"timer","name":"pasta timer","device":"kitchen-voice","room":"Kitchen","ends_at":1000000.0}]})", 0);
  TimerViews tv;
  TEST_ASSERT_EQUAL(int(TimerScreen::Ringing), int(tv.screen(v, 0, false, false, false)));
  TEST_ASSERT_FALSE(tv.wakes(v, 0, false, false, false));  // lit room: shown, but it wakes nothing
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 0, false, true, false)));
  tv.open_rings(100);
  TEST_ASSERT_EQUAL(int(TimerScreen::Ringing), int(tv.screen(v, 100, false, true, false)));
  TEST_ASSERT_TRUE(tv.wakes(v, 100, false, true, false));
  const auto rs = TimerViews::rings(v);
  TEST_ASSERT_FALSE(rs[0].own);
  TEST_ASSERT_EQUAL_STRING("Kitchen", rs[0].room.c_str());
}

static void test_doorbell_is_above_a_ring_and_a_users_turn_covers_it() {
  VoiceState v = linked();
  v.apply(R"({"t":"timers","list":[{"id":"t","kind":"timer","name":"tea timer","ends_at":1000000.0,"ringing":true}]})", 0);
  TimerViews tv;
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 0, false, false, true)));
  v.apply(R"({"t":"state","phase":"listening","turn":3})", 0);
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 0, false, false, false)));
  v.apply(R"({"t":"state","phase":"speaking","turn":4,"alert":true})", 0);
  TEST_ASSERT_EQUAL(int(TimerScreen::Ringing), int(tv.screen(v, 0, false, false, false)));  // the alert turn's own
}

static void test_show_asked_and_set_from_the_server() {
  VoiceState v = linked();
  v.apply(kTwo, 0);
  TimerViews tv;
  // "set": 5 s over a page
  tv.show("t", "set", 1000);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 5900, false, false, false)));
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 6000, false, false, false)));
  // a finger on it: the full 15 s
  tv.show("t", "set", 10000);
  tv.touch(12000);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 26000, false, false, false)));
  // "asked" over idle after a minimise: back, and no timeout there
  tv.set_idle(true);
  tv.minimise(30000);
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 30000, true, false, false)));
  tv.show("p", "asked", 31000);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 100000, true, false, false)));
  TEST_ASSERT_EQUAL_STRING("p", tv.focus(31000).c_str());
  TEST_ASSERT_EQUAL_STRING("", tv.focus(100000).c_str());  // after its 15 s the idle view shows every timer
  tv.minimise(100000);  // `hide`
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 100000, true, false, false)));
}

static void test_asked_by_voice_counts_from_the_turns_end() {
  VoiceState v = linked();
  v.apply(kTwo, 0);
  TimerViews tv;
  v.apply(R"({"t":"state","phase":"speaking","turn":3})", 1000);
  tv.show("", "asked", 1000);
  for (uint32_t t = 1000; t <= 20000; t += 1000) tv.update(v, t);  // a long answer
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 20000, false, false, false)));  // the turn covers it
  TEST_ASSERT_TRUE(tv.opened(20000));
  v.apply(R"({"t":"state","phase":"idle","turn":3})", 20000);
  tv.update(v, 20000);
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 34000, false, false, false)));
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 35500, false, false, false)));
}

static void test_a_just_set_focus_goes_with_its_5_s_so_the_idle_view_shows_cards() {
  // #87 (bench run Dec 28): three timers, the last one just set by voice (`show` "set" focused on it). After its
  // 5 s the idle view showed only that timer as one ring; it should show the cards of all three.
  VoiceState v = linked();
  v.apply(R"({"t":"timers","list":[)"
          R"({"id":"e","kind":"timer","label":"egg","name":"egg timer","duration_s":120,"ends_at":1000120.0},)"
          R"({"id":"r","kind":"timer","label":"rice","name":"rice timer","duration_s":900,"ends_at":1000900.0},)"
          R"({"id":"b","kind":"timer","label":"bean","name":"bean timer","duration_s":120,"ends_at":1000125.0}]})", 0);
  TimerViews tv;
  tv.set_idle(true);
  tv.show("b", "set", 1000);
  tv.update(v, 1000);
  TEST_ASSERT_EQUAL_STRING("b", tv.focus(1000).c_str());
  TEST_ASSERT_EQUAL_STRING("", tv.focus(6000).c_str());  // the 5 s are up: no focus, even before update()
  tv.update(v, 6000);
  TEST_ASSERT_FALSE(tv.opened(6000));
  TEST_ASSERT_EQUAL(int(TimerScreen::Timers), int(tv.screen(v, 6000, true, false, false)));  // the idle view
  TEST_ASSERT_EQUAL_STRING("", tv.focus(6000).c_str());
  // a later tap on a chip focuses again
  tv.open("r", 7000);
  TEST_ASSERT_EQUAL_STRING("r", tv.focus(7000).c_str());
}

static void test_idle_view_counts_as_up_under_the_persons_turn() {
  // #89 (bench run Dec 28): "close the timer" said over the idle timer view. The wake word brings the person's turn
  // up, which covers the view; the screen then told the server the view was down, so the model heard "close the
  // timer" and cancelled it. The idle view is still up for "close" while the turn covers it.
  VoiceState v = linked();
  v.apply(kTwo, 0);
  TimerViews tv;
  tv.set_idle(true);
  tv.update(v, 0);
  TEST_ASSERT_TRUE(tv.timers_up(v, 0, true, false, false));
  v.apply(R"({"t":"state","phase":"listening","turn":3})", 1000);
  tv.update(v, 1000);
  TEST_ASSERT_EQUAL(int(TimerScreen::None), int(tv.screen(v, 1000, true, false, false)));  // the turn covers it
  TEST_ASSERT_TRUE(tv.timers_up(v, 1000, true, false, false));                            // but it is up
  TEST_ASSERT_FALSE(tv.timers_up(v, 1000, false, false, false));  // over another page, nothing opened: not up
  TEST_ASSERT_FALSE(tv.timers_up(v, 1000, true, false, true));    // the doorbell is above it
  tv.minimise(1000);                                              // the server's `hide`
  TEST_ASSERT_FALSE(tv.timers_up(v, 1000, true, false, false));
  // an opened view over another page is up under the turn too
  tv.open("", 2000);
  TEST_ASSERT_TRUE(tv.timers_up(v, 2000, false, false, false));
}

static void test_next_alarm_within_12_hours() {
  VoiceState v = linked();
  TEST_ASSERT_NULL(TimerViews::next_alarm(v, 0));
  v.apply(R"({"t":"timers","list":[)"
          R"({"id":"far","kind":"alarm","clock":"7:00 PM","ends_at":1050000.0},)"
          R"({"id":"b","kind":"alarm","clock":"6:30 AM","ends_at":1020000.0},)"
          R"({"id":"a","kind":"alarm","clock":"5:00 AM","ends_at":1010000.0},)"
          R"({"id":"t","kind":"timer","name":"tea timer","ends_at":1000100.0}]})", 0);
  const VoiceTimer* a = TimerViews::next_alarm(v, 0);
  TEST_ASSERT_NOT_NULL(a);
  TEST_ASSERT_EQUAL_STRING("a", a->id.c_str());  // the soonest; "far" is 13.9 hours off and timers never count
  v.apply(R"({"t":"timers","list":[{"id":"a","kind":"alarm","clock":"5:00 AM","ends_at":1000000.0,"ringing":true},)"
          R"({"id":"far","kind":"alarm","clock":"7:00 PM","ends_at":1050000.0}]})", 0);
  TEST_ASSERT_NULL(TimerViews::next_alarm(v, 0));  // ringing is the ringing view's; the other is too far off
  TEST_ASSERT_NOT_NULL(TimerViews::next_alarm(v, 10000000));  // 10000 s later it is within 12 hours
}

static void test_a_ring_that_runs_out_is_missed_for_30_minutes() {
  VoiceState v = linked();
  TimerViews tv;
  v.apply(R"({"t":"timers","list":[{"id":"t","kind":"timer","name":"tea timer","ends_at":1000000.0,"ringing":true}]})", 0);
  tv.update(v, 0);
  v.apply(R"({"t":"timers","list":[]})", 300000);  // dropped by the server after 5 minutes
  tv.update(v, 300000);
  TEST_ASSERT_EQUAL(1, tv.missed().size());
  TEST_ASSERT_EQUAL_STRING("tea timer", tv.missed()[0].name.c_str());
  tv.update(v, 300000 + TimerViews::kMissedMs);
  TEST_ASSERT_EQUAL(0, tv.missed().size());
  // stopped after 10 s: not missed
  v.apply(R"({"t":"timers","list":[{"id":"u","kind":"timer","name":"egg timer","ends_at":1000400.0,"ringing":true}]})", 400000);
  tv.update(v, 400000);
  v.apply(R"({"t":"timers","list":[]})", 410000);
  tv.update(v, 410000);
  TEST_ASSERT_EQUAL(0, tv.missed().size());
}

static void test_messages() {
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"timer.stop\",\"ids\":[\"a\",\"b\"]}", voice_msg_timer_stop({"a", "b"}).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"timer.extend\",\"id\":\"a\",\"s\":60}", voice_msg_timer_extend("a", 60).c_str());
}

static void test_a_link_drop_is_not_a_missed_ring() {
  VoiceState v = linked();
  TimerViews tv;
  v.apply(R"({"t":"rings","list":[{"id":"k","name":"pasta timer","ends_at":1000000.0}]})", 0);
  tv.update(v, 0);
  v.set_link(false, 299000);  // the kitchen's timer is still ringing; this screen just can't see it
  tv.update(v, 299000);
  TEST_ASSERT_EQUAL(0, tv.missed().size());
}

static void test_rings_forgotten_when_the_link_drops() {
  VoiceState v = linked();
  v.apply(R"({"t":"rings","list":[{"id":"k","name":"pasta timer","ends_at":1000000.0}]})", 0);
  TEST_ASSERT_EQUAL(1, v.rings().size());
  v.set_link(false, 10);
  TEST_ASSERT_EQUAL(0, v.rings().size());
}

void test_chips_keep_the_order_they_came_in() {
  ChipOrder o;
  using V = std::vector<std::string>;
  TEST_ASSERT_TRUE(o.order({"pasta", "tea"}) == V({"pasta", "tea"}));
  // an alert comes after them; the tea timer starts ringing and keeps its place (never moved to the front)
  TEST_ASSERT_TRUE(o.order({"n:wind", "tea", "pasta"}) == V({"pasta", "tea", "n:wind"}));
  // pasta ends: the others close up; a new timer goes last
  TEST_ASSERT_TRUE(o.order({"tea", "n:wind", "eggs"}) == V({"tea", "n:wind", "eggs"}));
  // all gone, then back: the order is new
  TEST_ASSERT_TRUE(o.order({}).empty());
  TEST_ASSERT_TRUE(o.order({"eggs", "tea"}) == V({"eggs", "tea"}));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_running_keeps_the_order_set_and_leaves_out_alarms);
  RUN_TEST(test_chip_tap_opens_for_15_s_and_minimise_closes);
  RUN_TEST(test_idle_shows_the_timers_until_minimised_then_again_after_leaving_idle);
  RUN_TEST(test_cancel_needs_a_second_tap_within_3_s);
  RUN_TEST(test_own_ring_takes_over_even_in_the_dark_and_wakes);
  RUN_TEST(test_another_devices_ring_waits_in_the_dark_until_tapped);
  RUN_TEST(test_doorbell_is_above_a_ring_and_a_users_turn_covers_it);
  RUN_TEST(test_show_asked_and_set_from_the_server);
  RUN_TEST(test_asked_by_voice_counts_from_the_turns_end);
  RUN_TEST(test_next_alarm_within_12_hours);
  RUN_TEST(test_a_ring_that_runs_out_is_missed_for_30_minutes);
  RUN_TEST(test_messages);
  RUN_TEST(test_a_just_set_focus_goes_with_its_5_s_so_the_idle_view_shows_cards);
  RUN_TEST(test_idle_view_counts_as_up_under_the_persons_turn);
  RUN_TEST(test_a_link_drop_is_not_a_missed_ring);
  RUN_TEST(test_rings_forgotten_when_the_link_drops);
  RUN_TEST(test_chips_keep_the_order_they_came_in);
  return UNITY_END();
}
