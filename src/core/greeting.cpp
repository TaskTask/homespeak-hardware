// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/greeting.h"

DayPart day_part(int hour) {
  if (hour >= 5 && hour < 12) return DayPart::Morning;
  if (hour >= 12 && hour < 17) return DayPart::Afternoon;
  if (hour >= 17 && hour < 22) return DayPart::Evening;
  return DayPart::Night;
}

void Greeter::cue(uint32_t now_ms) {
  if (!enabled_) return;
  pending_ = true;
  pending_since_ = now_ms;
}

void Greeter::on_tap(uint32_t now_ms) { cue(now_ms); }

bool Greeter::on_lux(float lux, uint32_t now_ms) {
  if (!(lux >= 0.f)) return false;  // NaN or negative: not a reading
  if (!has_level_ || now_ms - last_lux_ms_ > kGapMs) {
    has_level_ = true;
    level_ = lux;
    last_lux_ms_ = now_ms;
    return false;
  }
  const uint32_t dt = now_ms - last_lux_ms_;
  last_lux_ms_ = now_ms;
  if (lux >= kMinLux && lux >= level_ * kRatio && lux - level_ >= kMinRise) {
    level_ = lux;  // the new room level: one step, one cue
    cue(now_ms);
    return true;
  }
  const float a = static_cast<float>(dt) / static_cast<float>(kBaselineMs + dt);
  level_ += a * (lux - level_);
  return false;
}

DayPart Greeter::poll(uint32_t now_ms, const std::tm* local, bool free) {
  if (!pending_) return DayPart::Night;
  if (!enabled_ || local == nullptr || now_ms - pending_since_ > kPendingMs) {
    pending_ = false;  // off, no clock yet, or the screen stayed busy: this cue lapses
    return DayPart::Night;
  }
  const DayPart part = day_part(local->tm_hour);
  const int day = (local->tm_year + 1900) * 400 + local->tm_yday;
  if (part == DayPart::Night || (day == greeted_day_ && part == greeted_part_)) {
    pending_ = false;
    return DayPart::Night;
  }
  if (!free) return DayPart::Night;  // waits for the screen, up to kPendingMs
  pending_ = false;
  greeted_day_ = day;
  greeted_part_ = part;
  return part;
}

std::string Greeter::title(DayPart p) const {
  if (p == DayPart::Night) return std::string();
  const std::string& t = text_.title[static_cast<int>(p) - 1];
  if (!t.empty()) return t;
  switch (p) {
    case DayPart::Morning:
      return "Good morning";
    case DayPart::Afternoon:
      return "Good afternoon";
    default:
      return "Good evening";
  }
}
