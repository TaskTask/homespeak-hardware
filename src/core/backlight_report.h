// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Backlight duty (0-255) as the percentage HA sees: 0 only when the backlight is off.
uint8_t backlight_pct(uint8_t duty);

// When to publish the backlight sensor: on any change of a whole percentage point, but at most once a
// second so an easing duty doesn't flood the broker, and every 30 s regardless. Fed the current value every
// pass, the settled level goes out at most a second after the duty stops moving.
class BacklightReport {
 public:
  bool should_publish(uint8_t pct, uint32_t now_ms);
  void reset() { sent_ = false; }  // a new MQTT session publishes at once

 private:
  static constexpr uint32_t kPeriodMs = 30000;
  static constexpr uint32_t kMinGapMs = 1000;
  bool sent_ = false;
  uint8_t last_ = 0;
  uint32_t last_ms_ = 0;
};
