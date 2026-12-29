// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// What the built-in timer screens show (Homespeak docs/ux/2026-12-20-screen-builtins.md, D103 to D105), from a
// VoiceState and what the person did. Portable: no LVGL or Arduino, unit tested natively.
//
//   - The timer view: one timer full screen, or cards for several, in the order they were set. Opened by a tap on a
//     timer chip (it goes back 15 s after the last touch, or with Minimise), or shown as the idle screen while a
//     timer runs (over the clock or the photos, for as long as one runs).
//   - The ringing view: every ring this screen should show, a takeover. This device's rings always; another
//     device's (from `rings`) too, unless the room is dark, where they wait as a chip until tapped.
//   - Missed rings: a ring that ran out with nobody stopping it leaves a dim chip for 30 minutes.
#include <cstdint>
#include <string>
#include <vector>

#include "core/voice_state.h"

struct ShownRing {
  std::string id, kind, name, room, clock;  // clock: an alarm's time ("6:30 AM")
  std::string label;                         // the timer's own word ("pasta"), for short names
  double ends_at = 0;
  double duration_s = 0;
  bool own = false;  // rings on this screen's device: +1 min / Snooze are offered, and it lights a dark room
  bool alarm() const { return kind == "alarm"; }
};

struct MissedRing {
  std::string id, name;
  double ended_at = 0;     // server clock, when it started ringing
  uint32_t until_ms = 0;   // the chip goes at this local ms
};

// Alert: a text alert full screen (core/alert_views.h decides which; the timer screens draw it).
enum class TimerScreen { None, Timers, Ringing, Alert };

class TimerViews {
 public:
  static constexpr uint32_t kOpenMs = 15000;        // an opened timer view goes back this long after the last touch
  static constexpr uint32_t kArmMs = 3000;          // "Tap again to cancel" waits this long for the second tap
  static constexpr uint32_t kMissedMs = 30u * 60u * 1000u;
  static constexpr double kTimerRingMaxS = 300.0;   // the server drops a ring after this (RING_MAX_S)
  static constexpr double kAlarmRingMaxS = 600.0;   // ALARM_RING_MAX_S

  // The timers that run (kind timer, not ringing), in the order they were set.
  static std::vector<const VoiceTimer*> running(const VoiceState& v);
  // The next alarm set on this screen's device within `within_s` (12 hours), not ringing; nullptr if none. It shows
  // as a small line on the clock and the photos (#94).
  static const VoiceTimer* next_alarm(const VoiceState& v, uint32_t now_ms, double within_s = 12 * 3600.0);
  // The rings this screen knows of: `rings` when the server sends it, else its own device's ringing timers.
  // `own` marks this device's.
  static std::vector<ShownRing> rings(const VoiceState& v);

  static constexpr uint32_t kSetMs = 5000;          // a timer just set by voice shows this long (`show` "set")
  // A tap on a timer chip, or on a card: the view opens, focused on that timer ("" for all of them), for open_ms
  // after the last touch (a turn the person started holds it: the time counts from the turn's end).
  void open(const std::string& focus, uint32_t now_ms, uint32_t open_ms = kOpenMs);
  // The server's `show{view: timers}` (#89): "asked" opens it for 15 s, and over idle brings it back if minimised;
  // "set" opens it for 5 s.
  void show(const std::string& focus, const std::string& reason, uint32_t now_ms);
  // The view is opened and not timed out (whether or not something covers it now): what `view{timers}` reports.
  bool opened(uint32_t now_ms) const { return opened_ && now_ms - touch_ms_ < open_ms_; }
  // A tap on a ring chip: the ringing view shows even in a dark room or over the doorbell.
  void open_rings(uint32_t now_ms);
  // Minimise, or a swipe down: back to what was under it. Over idle it stays down until the page leaves idle.
  void minimise(uint32_t now_ms);
  // A finger on the view: its 15 s start again.
  void touch(uint32_t now_ms) {
    touch_ms_ = now_ms;
    if (open_ms_ < kOpenMs) open_ms_ = kOpenMs;
  }
  // The × on a timer: true when this tap confirms (a second tap on the same timer within kArmMs).
  bool cancel_tap(const std::string& id, uint32_t now_ms);
  // The timer whose × waits for its second tap ("" if none).
  std::string armed(uint32_t now_ms) const;
  // The timer an opened view is focused on; "" once the view's time is up (the idle view shows them all, #87).
  std::string focus(uint32_t now_ms) const { return opened(now_ms) ? focus_ : std::string(); }

  // Call on every change of the timer lists (and each second): notes rings that ran out (missed) and forgets
  // a focus on a timer that is gone.
  void update(const VoiceState& v, uint32_t now_ms);
  // Call each frame with whether the page is the clock or the photos: leaving idle re-arms the idle timer view.
  void set_idle(bool idle);
  const std::vector<MissedRing>& missed() const { return missed_; }
  void dismiss_missed(const std::string& id);

  // What shows now. `idle`: the page is the clock or the photos. `dark`: the room is dark (the backlight is
  // off unless something wakes it). `doorbell`: the doorbell is up (it is above a ringing alarm or timer, D103).
  TimerScreen screen(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell) const;
  // Whether the timer view is up for "close" (what `view{timers}` reports): it shows now, or would show but for a
  // turn the person started covering it. The idle timer view counts too, so "close the timer" said over it (the
  // wake word brings the turn up first) closes it rather than reaching the model (#89).
  bool timers_up(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell) const;
  // Whether what shows should light a dark room: a ring on this screen's own device (or one tapped open).
  bool wakes(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell) const;

 private:
  TimerScreen screen_(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell, bool turn) const;
  std::string focus_;
  bool opened_ = false;
  uint32_t touch_ms_ = 0;
  uint32_t open_ms_ = kOpenMs;
  bool idle_minimised_ = false;   // minimised over idle: no idle timer view until the page leaves idle
  bool rings_opened_ = false;
  std::vector<std::string> rings_seen_;  // the ring ids shown when they were tapped open
  std::string armed_id_;
  uint32_t armed_ms_ = 0;
  struct Seen {
    std::string id, name;
    double ends_at = 0, ring_max = 0;
  };
  std::vector<Seen> ringing_;  // what rang at the last update, for missed rings
  std::vector<MissedRing> missed_;
};

// The header chips keep the order they came in, never re-sorted by time left, severity or ringing (D103; screen
// lists keep their order). A key seen first goes last; a key keeps its place while it is there (a timer that starts
// ringing stays where its chip was).
class ChipOrder {
 public:
  // `present`: the keys up now. Returns them in the order they first came (new ones in the order given).
  const std::vector<std::string>& order(const std::vector<std::string>& present);

 private:
  std::vector<std::string> seen_;
};
