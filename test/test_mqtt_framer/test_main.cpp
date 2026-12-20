// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <vector>

#include "core/mqtt_framer.h"

void setUp() {}
void tearDown() {}

namespace {

void feed(MqttFramer& f, const std::vector<uint8_t>& bytes) {
  for (uint8_t b : bytes) f.feed(b);
}

void test_starts_between_packets() {
  MqttFramer f;
  TEST_ASSERT_FALSE(f.mid_packet());
}

void test_pingresp_has_no_body() {
  MqttFramer f;
  f.feed(0xd0);
  TEST_ASSERT_TRUE(f.mid_packet());
  f.feed(0x00);
  TEST_ASSERT_FALSE(f.mid_packet());
}

void test_short_publish() {
  MqttFramer f;
  feed(f, {0x30, 0x05, 't', 'o', 'p', 'i'});
  TEST_ASSERT_TRUE(f.mid_packet());
  f.feed('c');
  TEST_ASSERT_FALSE(f.mid_packet());
}

// A 20000-byte doorbell frame: remaining length 0xa0 0x9c 0x01 (32 + 28*128 + 1*16384).
void test_frame_cut_short_is_mid_packet() {
  MqttFramer f;
  feed(f, {0x30, 0xa0, 0x9c, 0x01});
  for (int i = 0; i < 19999; ++i) f.feed(0xff);
  TEST_ASSERT_TRUE(f.mid_packet());
  f.feed(0xd9);
  TEST_ASSERT_FALSE(f.mid_packet());
}

void test_packets_back_to_back() {
  MqttFramer f;
  feed(f, {0x30, 0x02, 'a', 'b', 0xd0, 0x00, 0x30, 0x01, 'x'});
  TEST_ASSERT_FALSE(f.mid_packet());
}

void test_reset_forgets_a_partial_packet() {
  MqttFramer f;
  feed(f, {0x30, 0x10, 1, 2, 3});
  f.reset();
  TEST_ASSERT_FALSE(f.mid_packet());
  feed(f, {0x20, 0x02, 0x00, 0x00});  // CONNACK
  TEST_ASSERT_FALSE(f.mid_packet());
}

void test_overlong_length_stays_mid_packet() {
  MqttFramer f;
  feed(f, {0x30, 0xff, 0xff, 0xff, 0xff});
  TEST_ASSERT_TRUE(f.mid_packet());
}

}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_starts_between_packets);
  RUN_TEST(test_pingresp_has_no_body);
  RUN_TEST(test_short_publish);
  RUN_TEST(test_frame_cut_short_is_mid_packet);
  RUN_TEST(test_packets_back_to_back);
  RUN_TEST(test_reset_forgets_a_partial_packet);
  RUN_TEST(test_overlong_length_stays_mid_packet);
  return UNITY_END();
}
