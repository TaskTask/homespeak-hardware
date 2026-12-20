// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// A touch on a dark or unreadable screen only wakes it.
class WakeGuard {
 public:
  // True: deliver the touch to the UI. False: swallow it; the caller wakes the screen.
  bool on_touch_down(uint8_t current_duty, uint8_t readable_duty) const {
    return current_duty >= readable_duty && current_duty > 0;
  }
};
