// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/interaction.h"

#include "core/layout.h"

bool TouchGate::sample(bool pressed, int x, int y, uint8_t duty, uint8_t readable_duty, TouchMode mode,
                       TouchAction* action) {
  TouchAction a = TouchAction::None;
  if (pressed && !down_) {
    photo_press_ = false;
    if (!guard_.on_touch_down(duty, readable_duty)) {
      a = TouchAction::Wake;
      swallow_ = true;
    } else if (mode == TouchMode::Screensaver) {
      a = TouchAction::ExitScreensaver;
      swallow_ = true;
    } else if (mode == TouchMode::Photo) {
      photo_press_ = true;  // a tap or a swipe: decided as it moves or when it lifts
      swallow_ = true;
      x0_ = x_ = x;
      y0_ = y_ = y;
    } else {
      a = TouchAction::Deliver;
      swallow_ = false;
    }
  } else if (pressed && photo_press_) {
    x_ = x;
    y_ = y;
    const int dx = x - x0_, dy = y - y0_;
    const int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (adx >= kSwipePx && adx * 2 > ady * 3) {
      a = dx < 0 ? TouchAction::SwipeNext : TouchAction::SwipePrev;
      photo_press_ = false;  // one swipe per press
    }
  } else if (!pressed && down_ && photo_press_) {
    // Lifted without a swipe. The panel may not say where it lifted: the last place it was down.
    const int dx = x_ - x0_, dy = y_ - y0_;
    const int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (adx < kSwipePx && ady < kSwipePx) a = TouchAction::ExitScreensaver;
    photo_press_ = false;
  }
  down_ = pressed;
  if (action != nullptr) *action = a;
  if (!pressed) {
    swallow_ = false;
    return false;
  }
  return !swallow_;
}

bool PressFilter::sample(bool pressed, int y, bool header, uint32_t now_ms, uint32_t shown_ms) {
  if (pressed && !down_) {
    const TouchZone zone = header ? touch_zone(y) : TouchZone::Body;
    swallow_ = zone == TouchZone::DeadBand || (zone == TouchZone::Body && now_ms - shown_ms < kSettleMs);
  }
  down_ = pressed;
  if (!pressed) swallow_ = false;
  return pressed && !swallow_;
}

void SleepTimer::on_touch(uint32_t now_ms) {
  last_ms_ = now_ms;
  if (!page_.empty()) armed_ = sleeps_on(page_);
}

void SleepTimer::on_page(const std::string& page, uint32_t now_ms) {
  page_ = page;
  last_ms_ = now_ms;
  armed_ = sleeps_on(page);
}

bool SleepTimer::sleeps_on(const std::string& page) {
  // The doorbell page has its own timeout (core/doorbell.h DoorbellTimer).
  return !(page.empty() || page == "screensaver" || page == "pageStartup" || page == "cardDoorbell" ||
           page == "cardPhoto");
}

bool SleepTimer::due(uint32_t now_ms) {
  if (!armed_ || timeout_ms_ == 0) return false;
  if (now_ms - last_ms_ < timeout_ms_) return false;
  armed_ = false;
  return true;
}

void SetpointDebounce::press(int value, uint32_t now_ms) {
  pending_ = true;
  value_ = value;
  last_ms_ = now_ms;
}

bool SetpointDebounce::due(uint32_t now_ms, int* value) {
  if (!pending_ || now_ms - last_ms_ < kDelayMs) return false;
  pending_ = false;
  if (value != nullptr) *value = value_;
  return true;
}

int step_setpoint(int value, int step, int min, int max, int direction) {
  int v = value + (direction > 0 ? step : -step);
  if (max > min) {
    if (v > max) v = max;
    if (v < min) v = min;
  }
  return v;
}
