// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The greeting when the room comes alive (core/greeting.h): the day's parts, the light step, once per part, never
// at night, and only on a free screen.
#include <unity.h>

#include "core/greeting.h"

void setUp() {}
void tearDown() {}

static std::tm at(int hour, int yday = 100, int year = 126) {
  std::tm tm{};
  tm.tm_hour = hour;
  tm.tm_yday = yday;
  tm.tm_year = year;
  return tm;
}

static Greeter on() {
  Greeter g;
  g.set_enabled(true);
  return g;
}

static void test_day_parts() {
  TEST_ASSERT_EQUAL(DayPart::Night, day_part(4));
  TEST_ASSERT_EQUAL(DayPart::Morning, day_part(5));
  TEST_ASSERT_EQUAL(DayPart::Morning, day_part(11));
  TEST_ASSERT_EQUAL(DayPart::Afternoon, day_part(12));
  TEST_ASSERT_EQUAL(DayPart::Afternoon, day_part(16));
  TEST_ASSERT_EQUAL(DayPart::Evening, day_part(17));
  TEST_ASSERT_EQUAL(DayPart::Evening, day_part(21));
  TEST_ASSERT_EQUAL(DayPart::Night, day_part(22));
  TEST_ASSERT_EQUAL(DayPart::Night, day_part(0));
}

static void test_off_by_default() {
  Greeter g;
  const std::tm tm = at(8);
  g.on_tap(1000);
  TEST_ASSERT_FALSE(g.pending());
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(1000, &tm, true));
}

static void test_tap_greets_once_per_part() {
  Greeter g = on();
  const std::tm morning = at(8);
  g.on_tap(1000);
  TEST_ASSERT_EQUAL(DayPart::Morning, g.poll(1000, &morning, true));
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(1010, &morning, true));  // shown: the cue is used
  g.on_tap(60000);
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(60000, &morning, true));  // the same morning
  TEST_ASSERT_FALSE(g.pending());
  const std::tm afternoon = at(13);
  g.on_tap(70000);
  TEST_ASSERT_EQUAL(DayPart::Afternoon, g.poll(70000, &afternoon, true));
  const std::tm next_morning = at(8, 101);
  g.on_tap(80000);
  TEST_ASSERT_EQUAL(DayPart::Morning, g.poll(80000, &next_morning, true));
}

static void test_never_at_night() {
  Greeter g = on();
  const std::tm night = at(23);
  g.on_tap(1000);
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(1000, &night, true));
  TEST_ASSERT_FALSE(g.pending());
  const std::tm early = at(3);
  TEST_ASSERT_TRUE(g.on_lux(0.2f, 2000) == false);
  TEST_ASSERT_TRUE(g.on_lux(80.f, 3000));
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(3000, &early, true));
}

static void test_waits_for_a_free_screen_then_lapses() {
  Greeter g = on();
  const std::tm tm = at(18);
  g.on_tap(1000);
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(1000, &tm, false));  // a ring is up
  TEST_ASSERT_TRUE(g.pending());
  TEST_ASSERT_EQUAL(DayPart::Evening, g.poll(1000 + Greeter::kPendingMs, &tm, true));
  g = on();
  g.on_tap(1000);
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(1000 + Greeter::kPendingMs + 1, &tm, true));  // too late
  TEST_ASSERT_FALSE(g.pending());
  // A lapsed cue didn't use up the evening.
  g.on_tap(9000);
  TEST_ASSERT_EQUAL(DayPart::Evening, g.poll(9000, &tm, true));
}

static void test_no_clock_no_greeting() {
  Greeter g = on();
  g.on_tap(1000);
  TEST_ASSERT_EQUAL(DayPart::Night, g.poll(1000, nullptr, true));
  TEST_ASSERT_FALSE(g.pending());
}

static void test_lamp_in_a_dark_room_is_a_step() {
  Greeter g = on();
  uint32_t t = 0;
  for (int i = 0; i < 30; ++i) TEST_ASSERT_FALSE(g.on_lux(0.3f, t += 1000));
  TEST_ASSERT_TRUE(g.on_lux(40.f, t += 1000));
  TEST_ASSERT_TRUE(g.pending());
  // The lamp staying on is not another step.
  for (int i = 0; i < 30; ++i) TEST_ASSERT_FALSE(g.on_lux(41.f, t += 1000));
}

static void test_room_lights_over_daylight_is_a_step() {
  Greeter g = on();
  uint32_t t = 0;
  for (int i = 0; i < 60; ++i) g.on_lux(12.f, t += 1000);
  TEST_ASSERT_TRUE(g.on_lux(150.f, t += 1000));
}

static void test_dawn_is_not_a_step() {
  Greeter g = on();
  // 0 to 200 lx over 30 minutes, a reading a second.
  uint32_t t = 0;
  for (int i = 0; i <= 1800; ++i) TEST_ASSERT_FALSE(g.on_lux(200.f * i / 1800.f, t += 1000));
  TEST_ASSERT_FALSE(g.pending());
}

static void test_shades_opening_over_twenty_seconds_is_a_step() {
  Greeter g = on();
  uint32_t t = 0;
  for (int i = 0; i < 60; ++i) g.on_lux(3.f, t += 1000);
  bool step = false;
  for (int i = 1; i <= 20; ++i) step = g.on_lux(3.f + 300.f * i / 20.f, t += 1000) || step;
  TEST_ASSERT_TRUE(step);
}

static void test_small_changes_are_not_steps() {
  Greeter g = on();
  uint32_t t = 0;
  for (int i = 0; i < 30; ++i) g.on_lux(1.f, t += 1000);
  TEST_ASSERT_FALSE(g.on_lux(9.f, t += 1000));   // under kMinLux: a phone screen, a hall light
  Greeter h = on();
  t = 0;
  for (int i = 0; i < 60; ++i) h.on_lux(200.f, t += 1000);
  TEST_ASSERT_FALSE(h.on_lux(400.f, t += 1000));  // a cloud passing: twice, not three times
}

static void test_first_reading_after_a_gap_is_not_a_step() {
  Greeter g = on();
  TEST_ASSERT_FALSE(g.on_lux(300.f, 1000));  // boot in a lit room
  TEST_ASSERT_FALSE(g.on_lux(0.2f, 2000));
  TEST_ASSERT_FALSE(g.on_lux(300.f, 2000 + Greeter::kGapMs + 1));  // the sensor was away
  TEST_ASSERT_FALSE(g.pending());
}

static void test_light_step_counts_even_when_off_but_never_cues() {
  Greeter g;  // off
  uint32_t t = 0;
  for (int i = 0; i < 30; ++i) g.on_lux(0.3f, t += 1000);
  TEST_ASSERT_TRUE(g.on_lux(40.f, t += 1000));
  TEST_ASSERT_FALSE(g.pending());
}

static void test_titles() {
  Greeter g;
  TEST_ASSERT_EQUAL_STRING("Good morning", g.title(DayPart::Morning).c_str());
  TEST_ASSERT_EQUAL_STRING("Good afternoon", g.title(DayPart::Afternoon).c_str());
  TEST_ASSERT_EQUAL_STRING("Good evening", g.title(DayPart::Evening).c_str());
  TEST_ASSERT_EQUAL_STRING("", g.title(DayPart::Night).c_str());
  GreetingText t;
  t.title[0] = "Morning, Ryan";
  t.line = "Sunny, 54°F. Dentist at 9:30";
  g.set_text(t);
  TEST_ASSERT_EQUAL_STRING("Morning, Ryan", g.title(DayPart::Morning).c_str());
  TEST_ASSERT_EQUAL_STRING("Good evening", g.title(DayPart::Evening).c_str());  // empty: the built-in
  TEST_ASSERT_EQUAL_STRING("Sunny, 54°F. Dentist at 9:30", g.line().c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_day_parts);
  RUN_TEST(test_off_by_default);
  RUN_TEST(test_tap_greets_once_per_part);
  RUN_TEST(test_never_at_night);
  RUN_TEST(test_waits_for_a_free_screen_then_lapses);
  RUN_TEST(test_no_clock_no_greeting);
  RUN_TEST(test_lamp_in_a_dark_room_is_a_step);
  RUN_TEST(test_room_lights_over_daylight_is_a_step);
  RUN_TEST(test_dawn_is_not_a_step);
  RUN_TEST(test_shades_opening_over_twenty_seconds_is_a_step);
  RUN_TEST(test_small_changes_are_not_steps);
  RUN_TEST(test_first_reading_after_a_gap_is_not_a_step);
  RUN_TEST(test_light_step_counts_even_when_off_but_never_cues);
  RUN_TEST(test_titles);
  return UNITY_END();
}
