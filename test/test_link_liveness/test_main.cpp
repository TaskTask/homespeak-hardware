// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/link_liveness.h"

void setUp() {}
void tearDown() {}

static void test_a_slow_link_that_keeps_talking_is_alive() {
  LinkLiveness l;
  l.connected(1000);
  // Something arrives every 20 s (a pong late behind a doorbell frame): never dead.
  for (uint32_t t = 1000; t < 200000; t += 20000) {
    TEST_ASSERT_FALSE(l.dead(t + 19999));
    l.heard(t + 20000);
  }
}

static void test_dead_after_45_s_of_nothing() {
  LinkLiveness l;
  l.connected(5000);
  TEST_ASSERT_FALSE(l.dead(5000 + kLinkDeadMs - 1));
  TEST_ASSERT_TRUE(l.dead(5000 + kLinkDeadMs));
  TEST_ASSERT_EQUAL_UINT32(kLinkDeadMs, l.quiet_ms(5000 + kLinkDeadMs));
  l.connected(100000);  // a new link starts fresh
  TEST_ASSERT_FALSE(l.dead(100001));
}

static void test_a_ping_every_15_s() {
  LinkLiveness l;
  l.connected(0);
  TEST_ASSERT_FALSE(l.ping_due(kLinkPingMs - 1));
  TEST_ASSERT_TRUE(l.ping_due(kLinkPingMs));
  TEST_ASSERT_FALSE(l.ping_due(kLinkPingMs + 10));
  TEST_ASSERT_TRUE(l.ping_due(2 * kLinkPingMs));
  l.heard(2 * kLinkPingMs + 5);  // hearing from the server does not move the ping
  TEST_ASSERT_TRUE(l.ping_due(3 * kLinkPingMs));
}

static void test_millis_wraparound() {
  LinkLiveness l;
  const uint32_t near_wrap = 0xFFFFFFFFu - 10000u;
  l.connected(near_wrap);
  TEST_ASSERT_FALSE(l.dead(near_wrap + 30000u));  // wrapped past zero, 30 s later
  TEST_ASSERT_TRUE(l.ping_due(near_wrap + kLinkPingMs));
  TEST_ASSERT_TRUE(l.dead(near_wrap + kLinkDeadMs));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_a_slow_link_that_keeps_talking_is_alive);
  RUN_TEST(test_dead_after_45_s_of_nothing);
  RUN_TEST(test_a_ping_every_15_s);
  RUN_TEST(test_millis_wraparound);
  return UNITY_END();
}
