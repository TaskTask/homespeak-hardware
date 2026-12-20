// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <map>

#include "core/veml7700.h"

using namespace veml7700;

void setUp() {}
void tearDown() {}

namespace {

// A VEML7700 on a fake bus: lux in, counts out for whatever range was last written.
struct FakeSensor : Veml7700Bus {
  std::map<uint8_t, uint16_t> regs;
  float lux = 0.f;
  bool present = true;
  int writes = 0;
  int attempts = 0;

  bool write16(uint8_t reg, uint16_t v) override {
    ++attempts;
    if (!present) return false;
    regs[reg] = v;
    ++writes;
    return true;
  }
  bool read16(uint8_t reg, uint16_t* v) override {
    ++attempts;
    if (!present) return false;
    if (reg == kRegAls) {
      const uint16_t conf = regs[kRegConf];
      for (const Range& r : kRanges) {
        if (als_conf(r) == (conf & kConfMask)) {
          const float c = lux / resolution(r);
          *v = c >= 65535.f ? 65535 : static_cast<uint16_t>(c);
          return true;
        }
      }
      *v = 0;
      return true;
    }
    *v = regs[reg];
    return true;
  }
};

// Like the real part: after a config write the output keeps the old result until the measurement in
// flight under the old settings ends, then the first cycle under the new settings is partial.
struct LatchingSensor : FakeSensor {
  const uint32_t* clock = nullptr;
  uint16_t latched = 0;
  uint32_t fresh_at = 0;
  static uint16_t counts_for(float lux, uint16_t conf) {
    for (const Range& r : kRanges) {
      if (als_conf(r) == (conf & kConfMask)) {
        const float c = lux / resolution(r);
        return c >= 65535.f ? 65535 : static_cast<uint16_t>(c);
      }
    }
    return 0;
  }
  static uint16_t it_for(uint16_t conf) {
    for (const Range& r : kRanges) if (als_conf(r) == (conf & kConfMask)) return r.it_ms;
    return 100;
  }
  bool write16(uint8_t reg, uint16_t v) override {
    if (reg == kRegConf && present) {
      const uint16_t old = regs[kRegConf];
      if (static_cast<int32_t>(*clock - fresh_at) >= 0) latched = counts_for(lux, old);
      fresh_at = *clock + it_for(old) + it_for(v);
    }
    return FakeSensor::write16(reg, v);
  }
  bool read16(uint8_t reg, uint16_t* v) override {
    if (reg == kRegAls && present && static_cast<int32_t>(*clock - fresh_at) < 0) {
      ++attempts;
      *v = latched;
      return true;
    }
    if (reg == kRegAls && present && static_cast<int32_t>(*clock - (fresh_at + it_for(regs[kRegConf]))) < 0) {
      ++attempts;
      *v = counts_for(lux, regs[kRegConf]) / 10;  // partial first cycle
      return true;
    }
    return FakeSensor::read16(reg, v);
  }
};

// Polls every 10 ms for `ms`; returns the last lux seen (or -1).
float run(Veml7700& v, uint32_t& now, uint32_t ms) {
  float last = -1.f;
  for (uint32_t end = now + ms; now != end; now += 10) {
    if (v.poll(now)) last = *v.lux();
  }
  return last;
}

}  // namespace

static void test_conf_register_bits() {
  TEST_ASSERT_EQUAL_HEX16(0x0000, als_conf({Gain::x1, 100}));
  TEST_ASSERT_EQUAL_HEX16(0x0800 | (0b0011 << 6), als_conf({Gain::x2, 800}));
  TEST_ASSERT_EQUAL_HEX16(0x1000 | (0b1100 << 6), als_conf({Gain::x1_8, 25}));
  TEST_ASSERT_EQUAL_HEX16(0x1800, als_conf({Gain::x1_4, 100}));
  for (const Range& r : kRanges) TEST_ASSERT_EQUAL_HEX16(als_conf(r), als_conf(r) & kConfMask);
}

static void test_resolution_table() {
  // Vishay app note 84323 (06-Mar-2025), "Resolution and maximum detection range".
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0042f, resolution({Gain::x2, 800}));
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.0336f, resolution({Gain::x2, 100}));
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.0672f, resolution({Gain::x1, 100}));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.2688f, resolution({Gain::x1_4, 100}));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5376f, resolution({Gain::x1_8, 100}));
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.1504f, resolution({Gain::x1_8, 25}));
  TEST_ASSERT_FLOAT_WITHIN(5.f, 140926.f, 65535.f * resolution(kRanges[0]));  // max illuminance
  for (int i = 1; i < kRangeCount; ++i) {
    TEST_ASSERT_TRUE(resolution(kRanges[i]) < resolution(kRanges[i - 1]));  // ordered by sensitivity
  }
}

static void test_counts_to_lux() {
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.42f, counts_to_lux(100, {Gain::x2, 800}));
  TEST_ASSERT_FLOAT_WITHIN(1e-2f, 67.2f, counts_to_lux(1000, {Gain::x1, 100}));  // no correction at gain 1
  TEST_ASSERT_EQUAL_FLOAT(0.f, counts_to_lux(0, {Gain::x1_8, 25}));
}

static void test_high_lux_correction() {
  // The app note's worked example: 5581 counts at gain 1/4, 100 ms = 1500 lx, corrected to 1658 lx.
  TEST_ASSERT_FLOAT_WITHIN(1.f, 1658.f, counts_to_lux(5581, {Gain::x1_4, 100}));
  // Near-identity at low light even in the corrected ranges.
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.688f * 1.0023f, counts_to_lux(10, {Gain::x1_4, 100}));
  // Not applied at gain 1 or 2.
  TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0336f * 3000.f, counts_to_lux(3000, {Gain::x2, 100}));
}

static void test_next_range_holds_in_band() {
  TEST_ASSERT_EQUAL_INT(2, next_range(2, 100));
  TEST_ASSERT_EQUAL_INT(2, next_range(2, 5000));
  TEST_ASSERT_EQUAL_INT(2, next_range(2, 10000));
  TEST_ASSERT_EQUAL_INT(7, next_range(7, 10000));  // 42 lx: linear at gain 2
  TEST_ASSERT_EQUAL_INT(kRangeCount - 1, next_range(kRangeCount - 1, 0));  // already most sensitive
  TEST_ASSERT_EQUAL_INT(0, next_range(0, 60000));                         // already least
}

static void test_next_range_dark_jumps_to_most_sensitive() {
  TEST_ASSERT_EQUAL_INT(kRangeCount - 1, next_range(2, 0));
  TEST_ASSERT_EQUAL_INT(kRangeCount - 1, next_range(0, 5));   // 10.8 lx
  TEST_ASSERT_EQUAL_INT(6, next_range(2, 99));  // 26.6 lx: 6336 counts at 800 ms is over 5000, 400 ms is not
}

static void test_next_range_bright_and_saturated() {
  TEST_ASSERT_EQUAL_INT(0, next_range(kRangeCount - 1, 65535));
  TEST_ASSERT_EQUAL_INT(0, next_range(2, 65535));
  // 11000 counts at gain 2/800 ms = 46.2 lx; the most sensitive range under 5000 counts is 200 ms.
  TEST_ASSERT_EQUAL_INT(5, next_range(kRangeCount - 1, 11000));
  TEST_ASSERT_EQUAL_INT(0, next_range(2, 10500));  // 2822 lx
  TEST_ASSERT_EQUAL_INT(5, next_range(7, 10001));  // 42 lx: 400 ms would be 5000.5 counts
}

static void test_next_range_keeps_gain_1_and_2_below_100_lux() {
  // 3500 counts at gain 2/100 ms = 117.6 lx: too bright for gain 2 although far from 10000 counts.
  const int n = next_range(4, 3500);
  TEST_ASSERT_TRUE(n <= 2);
  TEST_ASSERT_TRUE(kRanges[n].gain == Gain::x1_4 || kRanges[n].gain == Gain::x1_8);
  // 60 lx at gain 1/4 (223 counts) is in band: stays, rather than flapping into gain 1.
  TEST_ASSERT_EQUAL_INT(2, next_range(2, 223));
  // 80 lx at gain 1 stays (hysteresis between 50 and 100 lx).
  TEST_ASSERT_EQUAL_INT(3, next_range(3, 1190));
}

static void test_driver_reads_dark_room() {
  FakeSensor s;
  s.lux = 0.3f;
  Veml7700 v(s);
  uint32_t now = 1000;
  v.begin(now);
  TEST_ASSERT_FALSE(v.lux().has_value());
  const float got = run(v, now, 6000);
  TEST_ASSERT_EQUAL_INT(kRangeCount - 1, v.range());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.3f, got);
}

static void test_driver_tracks_bright_room_and_back() {
  FakeSensor s;
  s.lux = 50000.f;
  Veml7700 v(s);
  uint32_t now = 0;
  v.begin(now);
  const float bright = run(v, now, 6000);
  TEST_ASSERT_TRUE(v.range() <= 1);
  TEST_ASSERT_TRUE(bright > 40000.f);  // the fake is linear, so the correction reads it high
  s.lux = 120.f;
  TEST_ASSERT_FLOAT_WITHIN(2.f, 120.f, run(v, now, 6000));
  s.lux = 0.8f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.8f, run(v, now, 6000));
}

// An ESP restart leaves the sensor on its last range (800 ms in a dim room); the first reading after
// boot must not be those counts read as the start range (5 lx came out as 333 lx on the board).
static void test_driver_first_reading_after_restart_is_not_stale() {
  LatchingSensor s;
  uint32_t now = 0;
  s.clock = &now;
  s.lux = 5.2f;
  s.regs[kRegConf] = als_conf(kRanges[kRangeCount - 1]);
  Veml7700 v(s);
  v.begin(now);
  int readings = 0;
  for (uint32_t end = now + 8000; now != end; now += 10) {
    if (v.poll(now)) {
      TEST_ASSERT_FLOAT_WITHIN(0.6f, 5.2f, *v.lux());
      ++readings;
    }
  }
  TEST_ASSERT_TRUE(readings >= 4);
}

static void test_driver_polls_about_once_a_second() {
  FakeSensor s;
  s.lux = 50.f;
  Veml7700 v(s);
  uint32_t now = 0;
  v.begin(now);
  run(v, now, 3000);  // settle on a range
  int readings = 0;
  for (uint32_t end = now + 10000; now != end; now += 10) readings += v.poll(now) ? 1 : 0;
  TEST_ASSERT_INT_WITHIN(1, 10, readings);
}

static void test_driver_falls_back_when_sensor_vanishes() {
  FakeSensor s;
  s.lux = 50.f;
  Veml7700 v(s);
  uint32_t now = 0;
  v.begin(now);
  run(v, now, 3000);
  TEST_ASSERT_TRUE(v.lux().has_value());
  s.present = false;
  run(v, now, 2500);  // fewer than kMaxFails misses keeps the last value
  run(v, now, 2000);
  TEST_ASSERT_FALSE(v.lux().has_value());
  // Retries are spaced out, not every poll: one try per kRetryMs.
  const int before = s.attempts;
  run(v, now, 20000);
  TEST_ASSERT_INT_WITHIN(1, 20000 / Veml7700::kRetryMs, s.attempts - before);
  // Plugged back in: set up again and reading within a retry period plus a measurement.
  s.present = true;
  s.regs.clear();
  run(v, now, Veml7700::kRetryMs + 3000);
  TEST_ASSERT_TRUE(v.lux().has_value());
  TEST_ASSERT_FLOAT_WITHIN(1.f, 50.f, *v.lux());
}

static void test_driver_reconfigures_after_sensor_reset() {
  FakeSensor s;
  s.lux = 0.3f;
  Veml7700 v(s);
  uint32_t now = 0;
  v.begin(now);
  run(v, now, 6000);
  TEST_ASSERT_EQUAL_INT(kRangeCount - 1, v.range());
  s.regs[kRegConf] = 0x0001;  // power-on default: shut down, gain 1, 100 ms
  run(v, now, 4000);
  TEST_ASSERT_EQUAL_HEX16(als_conf(kRanges[v.range()]), s.regs[kRegConf]);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.3f, *v.lux());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_conf_register_bits);
  RUN_TEST(test_resolution_table);
  RUN_TEST(test_counts_to_lux);
  RUN_TEST(test_high_lux_correction);
  RUN_TEST(test_next_range_holds_in_band);
  RUN_TEST(test_next_range_dark_jumps_to_most_sensitive);
  RUN_TEST(test_next_range_bright_and_saturated);
  RUN_TEST(test_next_range_keeps_gain_1_and_2_below_100_lux);
  RUN_TEST(test_driver_reads_dark_room);
  RUN_TEST(test_driver_tracks_bright_room_and_back);
  RUN_TEST(test_driver_first_reading_after_restart_is_not_stale);
  RUN_TEST(test_driver_polls_about_once_a_second);
  RUN_TEST(test_driver_falls_back_when_sensor_vanishes);
  RUN_TEST(test_driver_reconfigures_after_sensor_reset);
  return UNITY_END();
}
