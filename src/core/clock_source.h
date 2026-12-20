// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <ctime>
#include <string>

// Splits "1:08 PM" into "1:08" and "PM" (a trailing AM/PM, any case); else the whole string and "".
void split_ampm(const std::string& time, std::string* main, std::string* suffix);

// Shows the add-on's time string while it is fresh, else local SNTP time, in the add-on's style:
// 12-hour "1:08 PM" once the add-on has sent a time ending in AM/PM, else 24-hour "13:08".
class ClockSource {
 public:
  void on_addon_time(std::string s, uint32_t now_ms);
  // Protocol 2 sends no time, only the clock's style (core/p2.h, screen key kClock12h).
  void set_twelve_hour(bool on) { twelve_hour_ = on; }
  // local is null while SNTP has not synced.
  std::string display(uint32_t now_ms, const std::tm* local) const;

 private:
  static constexpr uint32_t kStaleMs = 120000;
  std::string addon_;
  uint32_t addon_ms_ = 0;
  bool has_addon_ = false;
  bool twelve_hour_ = false;
};
