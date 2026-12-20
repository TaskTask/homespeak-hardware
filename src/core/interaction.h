// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Touch and timer rules that sit between the touch panel, the UI and the add-on.
#include <cstdint>
#include <string>

#include "core/wake_guard.h"

enum class TouchAction {
  None,             // no new press
  Deliver,          // a press the UI should handle
  Wake,             // swallowed: the backlight was off or below the readable floor; brighten it
  ExitScreensaver,  // swallowed: a tap on the screensaver leaves it (bExit)
  SwipeNext,        // swallowed: a swipe left on the photo page, the next photo (the page stays)
  SwipePrev,        // swallowed: a swipe right on the photo page, the photo before
};

// What the screen under the finger is: a page (the UI takes the touch), the clock screensaver (a press leaves
// it at once), or the photo page, where a press is a tap (leave, on lift) or a horizontal swipe (another photo).
enum class TouchMode { Page, Screensaver, Photo };
// Only the backlight decides Wake, as it is when the finger goes down: a screen you can see
// (at or above the readable floor) takes the tap however long it was left alone; a dark one
// (off in a dark room) only wakes.

// Runs every touch sample through the wake rules. A swallowed press stays swallowed
// until the finger lifts, so the page that appears under it never sees the release.
class TouchGate {
 public:
  // Returns true when the UI should see the touch as pressed. `action` reports what a
  // new press (the press edge) did; it is None otherwise.
  bool sample(bool pressed, uint8_t duty, uint8_t readable_duty, bool screensaver, TouchAction* action) {
    return sample(pressed, 0, 0, duty, readable_duty, screensaver ? TouchMode::Screensaver : TouchMode::Page, action);
  }
  // With where the finger is (panel px), for the photo page: there a press says nothing when it goes down. It is a
  // swipe once it has moved kSwipePx sideways, more across than up or down (SwipeNext for right to left, said
  // while the finger is still down), else a tap when it lifts (ExitScreensaver) unless it wandered off as far
  // without being a swipe (then nothing).
  bool sample(bool pressed, int x, int y, uint8_t duty, uint8_t readable_duty, TouchMode mode, TouchAction* action);

  static constexpr int kSwipePx = 70;   // about a tenth of the panel's width: a deliberate move, not a wobbly tap

 private:
  WakeGuard guard_;
  bool down_ = false;
  bool swallow_ = false;
  bool photo_press_ = false;  // a press on the photo page, not yet a tap or a swipe
  int x0_ = 0, y0_ = 0, x_ = 0, y_ = 0;
};

// Presses the UI sees, after TouchGate. On a page with a title bar a press that starts in the
// dead band between the header and the body (core/layout.h) does nothing. A press on the body
// within kSettleMs of a new screen appearing does nothing either, so a second tap meant for the
// previous page's home button cannot press the tile now under it. The header is always live.
// A swallowed press stays swallowed until the finger lifts.
class PressFilter {
 public:
  static constexpr uint32_t kSettleMs = 300;
  // `y`: the touch, panel px. `header`: the page has a title bar. `shown_ms`: when the screen appeared.
  bool sample(bool pressed, int y, bool header, uint32_t now_ms, uint32_t shown_ms);

 private:
  bool down_ = false;
  bool swallow_ = false;
};

// After `timeout` seconds without a touch on a page other than the screensaver, the panel
// tells the add-on (sleepReached) once; it sends the screensaver back.
class SleepTimer {
 public:
  void set_timeout_s(uint32_t s) { timeout_ms_ = s * 1000u; }
  void on_touch(uint32_t now_ms);
  void on_page(const std::string& page, uint32_t now_ms);
  bool due(uint32_t now_ms);

 private:
  static bool sleeps_on(const std::string& page);
  std::string page_;
  uint32_t timeout_ms_ = 20000;
  uint32_t last_ms_ = 0;
  bool armed_ = false;
};

// The thermostat's -/+ buttons change the setpoint locally; the value goes to the add-on
// once the buttons have been left alone for kDelayMs.
class SetpointDebounce {
 public:
  static constexpr uint32_t kDelayMs = 1500;
  void press(int value, uint32_t now_ms);
  // True once per burst of presses, kDelayMs after the last one; value is the setpoint.
  bool due(uint32_t now_ms, int* value);
  bool pending() const { return pending_; }
  void cancel() { pending_ = false; }

 private:
  bool pending_ = false;
  int value_ = 0;
  uint32_t last_ms_ = 0;
};

// One -/+ step, kept within [min, max].
int step_setpoint(int value, int step, int min, int max, int direction);
