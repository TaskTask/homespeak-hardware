// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/backoff.h"
#include "core/link_retry.h"

void setUp() {}
void tearDown() {}

namespace {

void test_doubles_to_the_cap() {
  Backoff b(1000, 8000, 0);
  const uint32_t want[] = {1000, 2000, 4000, 8000, 8000, 8000};
  for (uint32_t w : want) TEST_ASSERT_EQUAL_UINT32(w, b.next(0));
  TEST_ASSERT_EQUAL_UINT32(6, b.attempts());
  b.reset();
  TEST_ASSERT_EQUAL_UINT32(1000, b.next(0));
}

void test_cap_that_is_not_a_power_of_two() {
  Backoff b(2000, 60000, 0);
  uint32_t last = 0;
  for (int i = 0; i < 10; ++i) last = b.next(0);
  TEST_ASSERT_EQUAL_UINT32(60000, last);  // 2, 4, 8, 16, 32, 60, 60...
}

void test_jitter_stays_in_its_band() {
  Backoff b(10000, 10000, 20);
  uint32_t lo = UINT32_MAX, hi = 0, r = 1;
  for (int i = 0; i < 10000; ++i) {
    r = r * 1664525u + 1013904223u;
    const uint32_t w = b.next(r);
    lo = w < lo ? w : lo;
    hi = w > hi ? w : hi;
  }
  TEST_ASSERT_TRUE(lo >= 8000 && lo < 8100);
  TEST_ASSERT_TRUE(hi <= 12000 && hi > 11900);
}

void test_huge_values_do_not_overflow() {
  Backoff b(0x40000000u, 0xF0000000u, 50);
  for (int i = 0; i < 40; ++i) TEST_ASSERT_TRUE(b.next(0xFFFFFFFFu) >= 0x20000000u);  // never wraps to a short wait
}

// The voice link: tries at once, backs off while Homespeak is away, starts over after a stable link.
void test_link_retry_schedule() {
  LinkRetry r(2000, 60000, 0, 30000);
  r.start_over(0);
  TEST_ASSERT_TRUE(r.due(0));
  r.attempted(0, 0);  // the server is down
  TEST_ASSERT_FALSE(r.due(1999));
  TEST_ASSERT_TRUE(r.due(2000));
  r.attempted(2000, 0);
  TEST_ASSERT_FALSE(r.due(5999));
  TEST_ASSERT_TRUE(r.due(6000));
  r.attempted(6000, 0);
  r.connected(9000);  // the server is back
  TEST_ASSERT_FALSE(r.due(100000));  // never while up
  r.disconnected(100000, 0);  // up 91 s: stable, so back to 2 s
  TEST_ASSERT_FALSE(r.due(101999));
  TEST_ASSERT_TRUE(r.due(102000));
}

// A server that takes the link and drops it at once keeps backing off.
void test_link_retry_flapping_server_backs_off() {
  LinkRetry r(2000, 60000, 0, 30000);
  r.start_over(0);
  uint32_t t = 0, wait = 0;
  for (int i = 0; i < 12; ++i) {
    while (!r.due(t)) ++t;
    r.attempted(t, 0);
    r.connected(t + 100);
    r.disconnected(t + 600, 0);  // up half a second
    wait = r.wait_ms(t + 600);
  }
  TEST_ASSERT_EQUAL_UINT32(60000, wait);
}

void test_link_retry_refused_waits_a_minute() {
  LinkRetry r(2000, 60000, 0, 30000);
  r.start_over(0);
  r.attempted(0, 0, true);
  TEST_ASSERT_FALSE(r.due(59999));
  TEST_ASSERT_TRUE(r.due(60000));
}

void test_link_retry_start_over_after_wifi() {
  LinkRetry r(2000, 60000, 0, 30000);
  r.start_over(0);
  r.connected(10);
  // Wi-Fi dropped while up (no disconnect event reaches the schedule): Wi-Fi back starts over, at once.
  r.start_over(50000);
  TEST_ASSERT_TRUE(r.due(50000));
}

}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_doubles_to_the_cap);
  RUN_TEST(test_cap_that_is_not_a_power_of_two);
  RUN_TEST(test_jitter_stays_in_its_band);
  RUN_TEST(test_huge_values_do_not_overflow);
  RUN_TEST(test_link_retry_schedule);
  RUN_TEST(test_link_retry_flapping_server_backs_off);
  RUN_TEST(test_link_retry_refused_waits_a_minute);
  RUN_TEST(test_link_retry_start_over_after_wifi);
  return UNITY_END();
}
