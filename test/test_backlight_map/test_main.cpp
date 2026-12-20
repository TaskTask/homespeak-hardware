// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The Waveshare 7B backlight mapping (core/backlight_map.h): the firmware's duty (0 off .. 255 full)
// onto the IO expander's inverted PWM register (0 brightest .. 247 dimmest) and enable pin.
#include <unity.h>

#include "core/backlight_map.h"
#include "core/brightness.h"

void setUp() {}
void tearDown() {}

using namespace backlight7b;

static void test_off_and_full() {
  TEST_ASSERT_FALSE(enabled_for_duty(0));
  TEST_ASSERT_TRUE(enabled_for_duty(1));
  TEST_ASSERT_EQUAL(kPwmBrightest, pwm_for_duty(255));
  TEST_ASSERT_EQUAL(kPwmDimmest, pwm_for_duty(0));
}

static void test_never_past_waveshares_cap() {
  for (int d = 0; d <= 255; ++d) TEST_ASSERT_TRUE(pwm_for_duty(static_cast<uint8_t>(d)) <= kPwmDimmest);
}

static void test_brighter_duty_never_dimmer() {
  for (int d = 2; d <= 255; ++d) {
    TEST_ASSERT_TRUE(pwm_for_duty(static_cast<uint8_t>(d)) <= pwm_for_duty(static_cast<uint8_t>(d - 1)));
  }
}

static void test_readable_floor_is_lit_and_dim() {
  const Brightness b;
  const uint8_t floor = b.readable_duty();  // 8%
  TEST_ASSERT_TRUE(enabled_for_duty(floor));
  // About 8% of the way up from the dimmest setting.
  TEST_ASSERT_INT_WITHIN(2, 227, pwm_for_duty(floor));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_off_and_full);
  RUN_TEST(test_never_past_waveshares_cap);
  RUN_TEST(test_brighter_duty_never_dimmer);
  RUN_TEST(test_readable_floor_is_lit_and_dim);
  return UNITY_END();
}
