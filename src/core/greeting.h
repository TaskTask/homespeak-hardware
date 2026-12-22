// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// A greeting when the room comes alive (TaskTask/homespeak#20): "Good morning" for a few seconds when a tap wakes
// the screen or the light sensor sees the room light up (a lamp, the room lights, the shades opening), at most once
// per morning, afternoon and evening, and never at night. It touches neither the backlight nor the page: it only
// says when to show the greeting and what it says. The screen's own setting turns it on (off by default); Homespeak
// may send the words (protocol 2 screen key 7), else the built-in ones are shown.
#include <cstdint>
#include <ctime>
#include <string>

enum class DayPart : uint8_t { Night = 0, Morning = 1, Afternoon = 2, Evening = 3 };

// Morning 5:00-11:59, afternoon 12:00-16:59, evening 17:00-21:59, night 22:00-4:59.
DayPart day_part(int hour);

// What Homespeak sends (screen key 7, `[7, [morning, afternoon, evening, line]]`): a title per part, empty for the
// built-in one, and a small second line (the weather, the next event), empty for none.
struct GreetingText {
  std::string title[3];
  std::string line;
};

class Greeter {
 public:
  // The light-step rule: a reading at least kMinLux, kRatio times the room's recent level and kMinRise lux above
  // it. The recent level is an average that follows the room over about kBaselineMs, so dawn's slow rise never
  // counts. A gap of kGapMs in the readings (no sensor, a restart) starts the level again from the next reading.
  static constexpr float kMinLux = 15.f;
  static constexpr float kRatio = 3.f;
  static constexpr float kMinRise = 10.f;
  static constexpr uint32_t kBaselineMs = 60000;
  static constexpr uint32_t kGapMs = 30000;
  // A cue (tap or light) waits this long for the screen to be free (lit, nothing over the page), then lapses.
  static constexpr uint32_t kPendingMs = 4000;
  // How long the greeting stays up.
  static constexpr uint32_t kShowMs = 5000;

  void set_enabled(bool on) { enabled_ = on; }
  bool enabled() const { return enabled_; }
  // A tap woke the screen or left the clock or the photos.
  void on_tap(uint32_t now_ms);
  // A light-sensor reading. True when it is a step up (the cue is then pending).
  bool on_lux(float lux, uint32_t now_ms);
  // Each pass. `local`: the local time, null while the clock isn't set. `free`: the panel is lit (not dark or
  // blanked) and nothing covers the page (a voice turn, a ring, an alert, the doorbell). Returns the part to greet
  // now (marked as greeted for today), or Night for nothing.
  DayPart poll(uint32_t now_ms, const std::tm* local, bool free);
  bool pending() const { return pending_; }

  void set_text(GreetingText t) { text_ = std::move(t); }
  // The words for a part: Homespeak's, else "Good morning", "Good afternoon" or "Good evening".
  std::string title(DayPart p) const;
  const std::string& line() const { return text_.line; }

 private:
  void cue(uint32_t now_ms);

  bool enabled_ = false;
  bool pending_ = false;
  uint32_t pending_since_ = 0;
  bool has_level_ = false;
  float level_ = 0.f;
  uint32_t last_lux_ms_ = 0;
  int greeted_day_ = -1;  // year * 400 + day of the year of the last greeting
  DayPart greeted_part_ = DayPart::Night;
  GreetingText text_;
};
