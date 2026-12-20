// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/clock_source.h"

#include <cctype>
#include <cstdio>
#include <utility>

void split_ampm(const std::string& time, std::string* main, std::string* suffix) {
  std::string m = time, x;
  if (m.size() >= 2) {
    const char a = static_cast<char>(std::toupper(static_cast<unsigned char>(m[m.size() - 2])));
    const char b = static_cast<char>(std::toupper(static_cast<unsigned char>(m[m.size() - 1])));
    if ((a == 'A' || a == 'P') && b == 'M') {
      x = std::string(1, a) + b;
      m.resize(m.size() - 2);
      while (!m.empty() && m.back() == ' ') m.pop_back();
    }
  }
  if (main != nullptr) *main = m;
  if (suffix != nullptr) *suffix = x;
}

void ClockSource::on_addon_time(std::string s, uint32_t now_ms) {
  std::string suffix;
  split_ampm(s, nullptr, &suffix);
  twelve_hour_ = !suffix.empty();
  addon_ = std::move(s);
  addon_ms_ = now_ms;
  has_addon_ = true;
}

std::string ClockSource::display(uint32_t now_ms, const std::tm* local) const {
  if (has_addon_ && now_ms - addon_ms_ <= kStaleMs) return addon_;
  if (local != nullptr) {
    char buf[12];
    if (!twelve_hour_) {
      std::strftime(buf, sizeof(buf), "%H:%M", local);
      return buf;
    }
    const int h = local->tm_hour % 12 == 0 ? 12 : local->tm_hour % 12;
    std::snprintf(buf, sizeof(buf), "%d:%02d %s", h, local->tm_min, local->tm_hour < 12 ? "AM" : "PM");
    return buf;
  }
  return addon_;
}
