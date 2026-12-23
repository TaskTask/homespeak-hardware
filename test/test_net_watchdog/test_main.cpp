// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/net_watchdog.h"

void setUp() {}
void tearDown() {}

namespace {

using A = NetWatchdog::Action;

void test_online_does_nothing() {
  NetWatchdog w(1000, 8000, 0);
  for (uint32_t t = 0; t < 20000; t += 100) TEST_ASSERT_TRUE(w.update(true, t) == A::kNone);
  TEST_ASSERT_EQUAL_UINT32(0, w.offline_ms(20000));
}

// Off: rejoin after 1 s, then after 2, 4, 8, 8, ... (no jitter here), and never anything else.
void test_rejoins_back_off_and_never_restart() {
  NetWatchdog w(1000, 8000, 0);
  uint32_t at[8] = {};
  int n = 0;
  for (uint32_t t = 100; t < 39000; t += 10) {
    const A a = w.update(false, t);
    if (a == A::kReconnectWifi && n < 8) at[n++] = t;
  }
  TEST_ASSERT_EQUAL_INT(6, n);  // 1.1, 3.1, 7.1, 15.1, 23.1, 31.1 s; next at 39.1
  const uint32_t want[] = {1100, 3100, 7100, 15100, 23100, 31100};
  for (int i = 0; i < 6; ++i) TEST_ASSERT_EQUAL_UINT32(want[i], at[i]);
}

void test_back_online_resets_the_clock_and_the_backoff() {
  NetWatchdog w(1000, 8000, 0);
  w.update(false, 0);
  TEST_ASSERT_TRUE(w.update(false, 1000) == A::kReconnectWifi);
  TEST_ASSERT_TRUE(w.update(false, 2900) == A::kNone);  // the next wait is 2 s
  TEST_ASSERT_TRUE(w.update(true, 2950) == A::kNone);
  w.update(false, 5000);  // off again: a fresh start, 1 s again
  TEST_ASSERT_TRUE(w.update(false, 5999) == A::kNone);
  TEST_ASSERT_TRUE(w.update(false, 6000) == A::kReconnectWifi);
  TEST_ASSERT_EQUAL_UINT32(1000, w.offline_ms(6000));
}

void test_millis_wrap() {
  NetWatchdog w(1000, 8000, 0);
  const uint32_t start = 0xFFFFFF00u;
  w.update(false, start);
  TEST_ASSERT_TRUE(w.update(false, start + 999) == A::kNone);
  TEST_ASSERT_TRUE(w.update(false, start + 1000) == A::kReconnectWifi);
  TEST_ASSERT_TRUE(w.update(false, start + 3000) == A::kReconnectWifi);
}

// The defaults over a week off the server (Homespeak down): a rejoin after 3 min, then at most every 30 min (with
// jitter), and no restart: there is no restart action at all.
void test_defaults_a_week_off_never_restart() {
  TEST_ASSERT_EQUAL_UINT32(180000, kNetReconnectMs);
  TEST_ASSERT_EQUAL_UINT32(1800000, kNetRejoinMaxMs);
  NetWatchdog w;
  uint32_t rnd = 12345;
  uint32_t last = 0, rejoins = 0, min_gap = UINT32_MAX, max_gap = 0;
  for (uint32_t t = 0; t < 7u * 24u * 3600u * 1000u; t += 1000) {
    rnd = rnd * 1664525u + 1013904223u;
    if (w.update(false, t, rnd) != A::kReconnectWifi) continue;
    if (rejoins > 0) {
      const uint32_t gap = t - last;
      if (gap < min_gap) min_gap = gap;
      if (gap > max_gap) max_gap = gap;
    }
    last = t;
    ++rejoins;
  }
  TEST_ASSERT_TRUE(rejoins > 300 && rejoins < 500);  // about one per 30 min
  TEST_ASSERT_TRUE(min_gap >= 288000);              // 6 min - 20 %
  TEST_ASSERT_TRUE(max_gap <= 2160000 + 1000);      // 30 min + 20 %
}

// Jitter spreads two screens that went offline at the same moment (a Homespeak restart).
void test_jitter_spreads_screens() {
  NetWatchdog a, b;
  a.update(false, 0, 1);
  b.update(false, 0, 999999);
  uint32_t ta = 0, tb = 0;
  for (uint32_t t = 0; t < 400000 && (ta == 0 || tb == 0); t += 100) {
    if (ta == 0 && a.update(false, t, 7) == A::kReconnectWifi) ta = t;
    if (tb == 0 && b.update(false, t, 7) == A::kReconnectWifi) tb = t;
  }
  TEST_ASSERT_TRUE(ta != 0 && tb != 0);
  TEST_ASSERT_TRUE(ta > tb ? ta - tb > 10000 : tb - ta > 10000);
}

}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_online_does_nothing);
  RUN_TEST(test_rejoins_back_off_and_never_restart);
  RUN_TEST(test_back_online_resets_the_clock_and_the_backoff);
  RUN_TEST(test_millis_wrap);
  RUN_TEST(test_defaults_a_week_off_never_restart);
  RUN_TEST(test_jitter_spreads_screens);
  return UNITY_END();
}
