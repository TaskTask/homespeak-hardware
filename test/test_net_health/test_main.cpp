// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/net_health.h"
#include "core/net_watchdog.h"
#include "core/wifi_join.h"

void setUp() {}
void tearDown() {}

namespace {

NetHealth paired_screen(bool wifi, bool voice_up) {
  NetHealth h;
  h.wifi = wifi;
  h.voice_expected = true;
  h.voice_up = voice_up;
  return h;
}

void test_a_paired_screen_is_online_only_with_its_voice_link() {
  TEST_ASSERT_TRUE(net_online(paired_screen(true, true)));
  TEST_ASSERT_FALSE(net_online(paired_screen(true, false)));  // the 7B on 2026-12-19: Wi-Fi up, no link for 15 h
  TEST_ASSERT_FALSE(net_online(paired_screen(false, false)));
}

void test_without_a_voice_link_wifi_is_enough() {
  NetHealth h;
  h.wifi = true;
  TEST_ASSERT_TRUE(net_online(h));
  h.wifi = false;
  TEST_ASSERT_FALSE(net_online(h));
}

void test_a_board_with_a_broker_goes_by_mqtt_alone() {
  NetHealth h;
  h.has_mqtt = true;
  h.wifi = true;
  h.voice_expected = true;
  h.voice_up = false;  // the pages still work over MQTT; a voice server outage mustn't restart the board
  h.mqtt_up = true;
  TEST_ASSERT_TRUE(net_online(h));
  h.mqtt_up = false;
  h.voice_up = true;
  TEST_ASSERT_FALSE(net_online(h));
}

void test_a_lost_voice_link_rejoins_wifi_then_restarts() {
  NetWatchdog w(1000, 3500);
  bool rejoined = false, restarted = false;
  for (uint32_t t = 0; t < 10000 && !restarted; t += 10) {
    const auto a = w.update(net_online(paired_screen(true, false)), t);
    if (a == NetWatchdog::Action::kReconnectWifi) rejoined = true;
    if (a == NetWatchdog::Action::kRestart) restarted = true;
  }
  TEST_ASSERT_TRUE(rejoined);
  TEST_ASSERT_TRUE(restarted);
}

void test_a_short_drop_of_the_link_does_nothing() {
  NetWatchdog w(1000, 3500);
  for (uint32_t t = 0; t < 900; t += 10)
    TEST_ASSERT_TRUE(w.update(net_online(paired_screen(true, false)), t) == NetWatchdog::Action::kNone);
  for (uint32_t t = 900; t < 5000; t += 10)
    TEST_ASSERT_TRUE(w.update(net_online(paired_screen(true, true)), t) == NetWatchdog::Action::kNone);
}

void test_the_screens_scan_every_channel_and_join_the_strongest_ap_without_modem_sleep() {
  TEST_ASSERT_TRUE(kWifiJoin.scan == WifiScan::kAllChannels);
  TEST_ASSERT_TRUE(kWifiJoin.sort == WifiSort::kBySignal);
  TEST_ASSERT_FALSE(kWifiJoin.modem_sleep);
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_a_paired_screen_is_online_only_with_its_voice_link);
  RUN_TEST(test_without_a_voice_link_wifi_is_enough);
  RUN_TEST(test_a_board_with_a_broker_goes_by_mqtt_alone);
  RUN_TEST(test_a_lost_voice_link_rejoins_wifi_then_restarts);
  RUN_TEST(test_a_short_drop_of_the_link_does_nothing);
  RUN_TEST(test_the_screens_scan_every_channel_and_join_the_strongest_ap_without_modem_sleep);
  return UNITY_END();
}
