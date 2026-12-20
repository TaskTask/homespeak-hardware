// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/veml7700.h"

namespace veml7700 {

namespace {

uint16_t it_bits(uint16_t it_ms) {
  switch (it_ms) {
    case 25: return 0b1100;
    case 50: return 0b1000;
    case 200: return 0b0001;
    case 400: return 0b0010;
    case 800: return 0b0011;
    default: return 0b0000;  // 100 ms
  }
}

// Gain relative to the maximum (2).
float gain_value(Gain g) {
  switch (g) {
    case Gain::x2: return 2.f;
    case Gain::x1_4: return 0.25f;
    case Gain::x1_8: return 0.125f;
    default: return 1.f;
  }
}

constexpr float kMaxResolution = 0.0042f;  // lx/count at gain 2, 800 ms

bool low_gain(Gain g) { return g == Gain::x1_8 || g == Gain::x1_4; }

}  // namespace

uint16_t als_conf(const Range& r) {
  // Bit 0 (ALS_SD) = 0 powers the sensor on; ALS_PERS (5:4) = 0 and ALS_INT_EN (1) = 0.
  return static_cast<uint16_t>((static_cast<uint16_t>(r.gain) << 11) | (it_bits(r.it_ms) << 6));
}

float resolution(const Range& r) {
  return kMaxResolution * (800.f / static_cast<float>(r.it_ms)) * (2.f / gain_value(r.gain));
}

float counts_to_lux(uint16_t counts, const Range& r) {
  const float lux = resolution(r) * static_cast<float>(counts);
  if (!low_gain(r.gain)) return lux;
  return (((6.0135e-13f * lux - 9.3924e-9f) * lux + 8.1488e-5f) * lux + 1.0023f) * lux;
}

int next_range(int idx, uint16_t counts) {
  if (idx < 0 || idx >= kRangeCount) return kStartRange;
  if (counts >= kSaturated) return 0;
  // Uncorrected lux: this only picks a range.
  const float lux = resolution(kRanges[idx]) * static_cast<float>(counts);
  const bool low = counts < kLowCounts && idx < kRangeCount - 1;
  const bool high = (counts > kHighCounts || (!low_gain(kRanges[idx].gain) && lux > kLinearLux)) && idx > 0;
  if (!low && !high) return idx;
  int best = 0;
  for (int j = 0; j < kRangeCount; ++j) {
    const bool linear = low_gain(kRanges[j].gain) || lux <= kLinearLux / 2;
    if (linear && lux / resolution(kRanges[j]) <= kHighCounts / 2) best = j;
  }
  if (low && best <= idx) best = idx + 1;
  if (high && best >= idx) best = idx - 1;
  return best;
}

}  // namespace veml7700

using namespace veml7700;

namespace {
bool due(uint32_t now, uint32_t at) { return static_cast<int32_t>(now - at) >= 0; }
constexpr uint16_t kMaxItMs = 800;

}  // namespace

void Veml7700::begin(uint32_t now_ms) {
  started_ = true;
  configured_ = false;
  valid_ = false;
  fails_ = 0;
  range_ = kStartRange;
  inflight_it_ms_ = kMaxItMs;  // an ESP restart leaves the sensor running whatever range it had
  due_ms_ = now_ms;
}

bool Veml7700::configure(uint32_t now_ms) {
  if (!bus_.write16(kRegPsm, 0) || !bus_.write16(kRegConf, als_conf(kRanges[range_]))) return false;
  configured_ = true;
  // After a config write the output keeps old counts until the measurement in flight (under the old
  // settings) ends, and the first cycle under the new ones can be partial; on the board, reading after
  // one new cycle gave 52 lx in a 5 lx room. So wait out the old cycle and two new ones.
  due_ms_ = now_ms + inflight_it_ms_ + 2u * kRanges[range_].it_ms + 50u;
  inflight_it_ms_ = kRanges[range_].it_ms;
  return true;
}

void Veml7700::fail(uint32_t now_ms) {
  configured_ = false;  // the sensor may have lost power; set it up again before reading
  inflight_it_ms_ = kMaxItMs;
  if (++fails_ >= kMaxFails) {
    valid_ = false;
    due_ms_ = now_ms + kRetryMs;
  } else {
    due_ms_ = now_ms + kPeriodMs;
  }
}

bool Veml7700::poll(uint32_t now_ms) {
  if (!started_ || !due(now_ms, due_ms_)) return false;
  if (!configured_) {
    if (!configure(now_ms)) fail(now_ms);
    return false;
  }
  uint16_t conf = 0, counts = 0;
  if (!bus_.read16(kRegConf, &conf) || !bus_.read16(kRegAls, &counts)) {
    fail(now_ms);
    return false;
  }
  fails_ = 0;
  if ((conf & kConfMask) != als_conf(kRanges[range_])) {
    // The sensor reset (brown-out, re-plug): its counts are from the default settings.
    if (!configure(now_ms)) fail(now_ms);
    return false;
  }
  counts_ = counts;
  const bool fresh = counts < kSaturated;
  if (fresh) {
    lux_ = counts_to_lux(counts, kRanges[range_]);
    valid_ = true;
  }
  const int next = next_range(range_, counts);
  if (next != range_) {
    range_ = next;
    if (!configure(now_ms)) fail(now_ms);
  } else {
    due_ms_ = now_ms + kPeriodMs;
  }
  return fresh;
}
