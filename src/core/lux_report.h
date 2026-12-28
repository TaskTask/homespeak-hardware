// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// When to publish the lux sensor: every 30 s, and whenever it moves more than 10%.
class LuxReport {
 public:
  bool should_publish(float lux, uint32_t now_ms);
  void reset() { sent_ = false; }  // a new session publishes at once

 private:
  static constexpr uint32_t kPeriodMs = 30000;
  bool sent_ = false;
  float last_ = 0.f;
  uint32_t last_ms_ = 0;
};
