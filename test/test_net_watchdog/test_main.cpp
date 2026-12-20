// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/net_watchdog.h"

void setUp() {}
void tearDown() {}

namespace {

using A = NetWatchdog::Action;

void test_online_does_nothing() {
  NetWatchdog w(1000, 5000);
  for (uint32_t t = 0; t < 20000; t += 100) TEST_ASSERT_TRUE(w.update(true, t) == A::kNone);
  TEST_ASSERT_EQUAL_UINT32(0, w.offline_ms(20000));
}

void test_reconnects_every_period_then_restarts() {
  NetWatchdog w(1000, 3500);
  int reconnects = 0;
  uint32_t restart_at = 0;
  for (uint32_t t = 100; t < 10000 && restart_at == 0; t += 10) {
    const A a = w.update(false, t);
    if (a == A::kReconnectWifi) ++reconnects;
    if (a == A::kRestart) restart_at = t;
  }
  TEST_ASSERT_EQUAL_INT(3, reconnects);  // at +1000, +2000, +3000
  TEST_ASSERT_EQUAL_UINT32(3600, restart_at);
}

void test_back_online_resets_the_clock() {
  NetWatchdog w(1000, 3500);
  w.update(false, 0);
  TEST_ASSERT_TRUE(w.update(false, 900) == A::kNone);
  TEST_ASSERT_TRUE(w.update(true, 950) == A::kNone);
  w.update(false, 3000);  // off again: a fresh start
  TEST_ASSERT_TRUE(w.update(false, 3900) == A::kNone);
  TEST_ASSERT_TRUE(w.update(false, 4000) == A::kReconnectWifi);
  TEST_ASSERT_EQUAL_UINT32(1000, w.offline_ms(4000));
}

void test_millis_wrap() {
  NetWatchdog w(1000, 3500);
  const uint32_t start = 0xFFFFFF00u;
  w.update(false, start);
  TEST_ASSERT_TRUE(w.update(false, start + 999) == A::kNone);
  TEST_ASSERT_TRUE(w.update(false, start + 1000) == A::kReconnectWifi);
  TEST_ASSERT_TRUE(w.update(false, start + 3500) == A::kRestart);
}

void test_defaults() {
  TEST_ASSERT_EQUAL_UINT32(180000, kNetReconnectMs);
  TEST_ASSERT_EQUAL_UINT32(900000, kNetRestartMs);
}

}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_online_does_nothing);
  RUN_TEST(test_reconnects_every_period_then_restarts);
  RUN_TEST(test_back_online_resets_the_clock);
  RUN_TEST(test_millis_wrap);
  RUN_TEST(test_defaults);
  return UNITY_END();
}
