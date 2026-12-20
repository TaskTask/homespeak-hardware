// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/lux_report.h"

#include <cmath>

bool LuxReport::should_publish(float lux, uint32_t now_ms) {
  bool go = !sent_ || now_ms - last_ms_ >= kPeriodMs;
  if (!go) {
    const float base = std::fabs(last_);
    go = base == 0.f ? lux != 0.f : std::fabs(lux - last_) > 0.1f * base;
  }
  if (go) {
    sent_ = true;
    last_ = lux;
    last_ms_ = now_ms;
  }
  return go;
}
