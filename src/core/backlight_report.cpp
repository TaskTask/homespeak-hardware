// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/backlight_report.h"

uint8_t backlight_pct(uint8_t duty) {
  if (duty == 0) return 0;
  const unsigned pct = (duty * 100u + 127u) / 255u;
  return static_cast<uint8_t>(pct == 0 ? 1 : pct);
}

bool BacklightReport::should_publish(uint8_t pct, uint32_t now_ms) {
  const uint32_t since = now_ms - last_ms_;
  const bool go = !sent_ || since >= kPeriodMs || (pct != last_ && since >= kMinGapMs);
  if (go) {
    sent_ = true;
    last_ = pct;
    last_ms_ = now_ms;
  }
  return go;
}
