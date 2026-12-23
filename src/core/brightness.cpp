// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/brightness.h"

#include <algorithm>
#include <cmath>

namespace {
float pct_to_duty(float pct) { return std::clamp(pct, 0.f, 100.f) * 255.f / 100.f; }
}  // namespace

Brightness::Brightness(BrightnessCfg cfg) : cfg_(cfg), duty_(pct_to_duty(cfg.min_readable_pct)) {}

uint8_t Brightness::readable_duty() const {
  return static_cast<uint8_t>(std::lround(pct_to_duty(cfg_.min_readable_pct)));
}

float Brightness::target_pct(std::optional<float> lux, uint8_t ceiling_pct, bool awake) const {
  const float floor_pct = cfg_.min_readable_pct;
  const float ceil_pct = std::max<float>(ceiling_pct, floor_pct);
  if (!lux && sensor_expected_) {
    // The sensor was there and isn't reading: dark stays dark, else dim (the floor, or a lower ceiling).
    if (dark_) return awake ? floor_pct : 0.f;
    return awake ? floor_pct : std::min<float>(ceiling_pct, floor_pct);
  }
  if (!lux) return awake ? std::min<float>(ceil_pct, 100.f) : std::min<float>(ceiling_pct, 100.f);
  if (dark_) return awake ? floor_pct : 0.f;
  const float lo = std::log(cfg_.dark_off_lux);
  const float hi = std::log(cfg_.full_lux);
  const float t = std::clamp((std::log(std::max(*lux, 1e-3f)) - lo) / (hi - lo), 0.f, 1.f);
  return floor_pct + t * (ceil_pct - floor_pct);
}

uint8_t Brightness::update(std::optional<float> lux, uint8_t addon_ceiling_pct, bool /*screensaver*/,
                           bool awake_override, float dt_s) {
  bool first_reading = false;
  if (awaiting_lux_) {
    if (lux) {
      awaiting_lux_ = false;
      first_reading = true;
    } else {
      waited_s_ += std::max(dt_s, 0.f);
      if (waited_s_ < cfg_.first_lux_timeout_s) {
        // Off until the sensor reads; a tap (or a setup screen) gets the readable floor, nothing more.
        duty_ = awake_override ? pct_to_duty(cfg_.min_readable_pct) : 0.f;
        return static_cast<uint8_t>(std::lround(duty_));
      }
      awaiting_lux_ = false;  // no reading in time: the sensor is unavailable; fall back dim (target_pct)
    }
  }
  if (!lux) {
    // Without a sensor, never go dark for lack of data. With one that stopped reading, a dark room stays dark.
    if (!sensor_expected_) dark_ = false;
    below_s_ = 0.f;
  } else if (dark_) {
    if (*lux > cfg_.dark_off_lux) dark_ = false;  // waking is immediate
  } else if (*lux < cfg_.dark_on_lux) {
    below_s_ += std::max(dt_s, 0.f);
    if (first_reading || below_s_ >= cfg_.dark_delay_s) dark_ = true;
  } else {
    below_s_ = 0.f;  // the light came back: start the wait over
  }
  if (dark_) below_s_ = 0.f;

  const float target = pct_to_duty(target_pct(lux, addon_ceiling_pct, awake_override));
  const float readable = pct_to_duty(cfg_.min_readable_pct);
  if (target <= 0.f && duty_ <= readable) {
    duty_ = 0.f;  // the lowest duty steps are black anyway
  } else if (target >= readable && duty_ < readable) {
    duty_ = readable;  // waking: be readable at once, then ease up
  } else {
    const float alpha = 1.f - std::exp(-std::max(dt_s, 0.f) / cfg_.tau_s);
    duty_ += (target - duty_) * alpha;
  }
  return static_cast<uint8_t>(std::clamp(std::lround(duty_), 0L, 255L));
}
