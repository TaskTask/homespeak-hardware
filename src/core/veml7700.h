// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <optional>

// VEML7700 ambient light sensor (Vishay, I2C 0x10): register math, auto-ranging and a
// non-blocking poll loop. The I2C transfers go through Veml7700Bus, so this file is portable
// and unit-tested; src/board/light_sensor.cpp supplies the Wire bus.
namespace veml7700 {

constexpr uint8_t kAddr = 0x10;
constexpr uint8_t kRegConf = 0x00;  // ALS_CONF
constexpr uint8_t kRegPsm = 0x03;   // power saving mode
constexpr uint8_t kRegAls = 0x04;   // ALS output counts

// ALS_GAIN field values (ALS_CONF bits 12:11).
enum class Gain : uint8_t { x1 = 0, x2 = 1, x1_8 = 2, x1_4 = 3 };

struct Range {
  Gain gain;
  uint16_t it_ms;  // integration time: 25, 50, 100, 200, 400 or 800
};

// Gain/integration-time steps, least sensitive first (the order of Vishay's app note: raise gain
// to 2 at 100 ms, then lengthen the integration time). Index 0 reads ~140 klx before saturating;
// the last reads 0.0042 lx per count, so a dark bedroom still gives tens to hundreds of counts.
constexpr Range kRanges[] = {
    {Gain::x1_8, 25}, {Gain::x1_8, 100}, {Gain::x1_4, 100}, {Gain::x1, 100},
    {Gain::x2, 100},  {Gain::x2, 200},   {Gain::x2, 400},   {Gain::x2, 800},
};
constexpr int kRangeCount = sizeof(kRanges) / sizeof(kRanges[0]);
constexpr int kStartRange = 2;  // gain 1/4, 100 ms: up to ~17 klx, safe in any room

// Counts outside [kLowCounts, kHighCounts] move to another range (Vishay's thresholds).
constexpr uint16_t kLowCounts = 100;
constexpr uint16_t kHighCounts = 10000;
constexpr uint16_t kSaturated = 0xFFFF;
// Gain 1 and 2 go non-linear above ~100 lx (app note), so those ranges are left above kLinearLux
// and only chosen at or below half of it.
constexpr float kLinearLux = 100.f;

// ALS_CONF value for a range: powered on, persistence 1, interrupt off.
uint16_t als_conf(const Range& r);
// The ALS_CONF bits this driver sets (gain, integration time, shutdown); the rest are reserved.
constexpr uint16_t kConfMask = 0x1BC1;

// Lux per count: 0.0042 lx/count at gain 2 and 800 ms, doubling for each halving of gain or
// integration time (Vishay's datasheet rev 1.8 and app note 84323 rev 06-Mar-2025; older
// revisions, and the Adafruit and ESPHome drivers, used 0.0036).
float resolution(const Range& r);

// Counts to lux. At gain 1/8 and 1/4 (the bright-light ranges) Vishay's polynomial corrects the
// sensor's non-linearity, as the app note "Designing the VEML7700 Into an Application" says to.
float counts_to_lux(uint16_t counts, const Range& r);

// The range to use after reading `counts` in range `idx`. Stays put while the counts are within
// the thresholds (and gain 1/2 within kLinearLux); otherwise jumps straight to the most sensitive
// range that keeps the same light under half of kHighCounts. Saturation drops to the least
// sensitive range.
int next_range(int idx, uint16_t counts);

}  // namespace veml7700

class Veml7700Bus {
 public:
  virtual ~Veml7700Bus() = default;
  // 16-bit registers, little-endian on the wire. Return false on any bus error.
  virtual bool write16(uint8_t reg, uint16_t value) = 0;
  virtual bool read16(uint8_t reg, uint16_t* value) = 0;
};

// Reads the sensor about once a second without ever waiting on it: call poll() from the main
// loop. After kMaxFails failed transfers in a row lux() is empty (callers fall back to the
// sensor-less path) and the driver tries to set the sensor up again every kRetryMs.
class Veml7700 {
 public:
  static constexpr uint32_t kPeriodMs = 1000;
  static constexpr uint32_t kRetryMs = 5000;
  static constexpr int kMaxFails = 3;

  explicit Veml7700(Veml7700Bus& bus) : bus_(bus) {}

  void begin(uint32_t now_ms);
  // True when a new lux reading came in on this call.
  bool poll(uint32_t now_ms);

  std::optional<float> lux() const { return valid_ ? std::optional<float>(lux_) : std::nullopt; }
  int range() const { return range_; }
  uint16_t counts() const { return counts_; }
  bool started() const { return started_; }

 private:
  bool configure(uint32_t now_ms);
  void fail(uint32_t now_ms);

  Veml7700Bus& bus_;
  bool started_ = false;
  bool configured_ = false;
  bool valid_ = false;
  int range_ = veml7700::kStartRange;
  int fails_ = 0;
  uint16_t counts_ = 0;
  float lux_ = 0.f;
  uint32_t due_ms_ = 0;
  uint16_t inflight_it_ms_ = 800;  // integration time the sensor is running now (unknown: the longest)
};
