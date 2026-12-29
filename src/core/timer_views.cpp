// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/timer_views.h"

#include <algorithm>

std::vector<const VoiceTimer*> TimerViews::running(const VoiceState& v) {
  std::vector<const VoiceTimer*> out;
  for (const auto& t : v.timers()) {
    if (!t.alarm() && !t.ringing) out.push_back(&t);
  }
  return out;
}

std::vector<ShownRing> TimerViews::rings(const VoiceState& v) {
  std::vector<ShownRing> out;
  auto own = [&](const std::string& id) {
    return std::any_of(v.timers().begin(), v.timers().end(), [&](const VoiceTimer& t) { return t.id == id; });
  };
  if (v.has_rings() && v.link_up()) {
    for (const auto& r : v.rings()) {
      ShownRing s{r.id, r.kind, r.name, r.room, r.clock, r.label, r.ends_at, r.duration_s, own(r.id)};
      out.push_back(s);
    }
  }
  // This device's own rings, also from its timer list: offline, or from a server that sends no `rings`.
  for (const auto& t : v.timers()) {
    if (!t.ringing || std::any_of(out.begin(), out.end(), [&](const ShownRing& s) { return s.id == t.id; })) continue;
    out.push_back(ShownRing{t.id, t.kind, t.name.empty() ? t.label : t.name, "", t.clock, t.label, t.ends_at, t.duration_s, true});
  }
  return out;
}

const VoiceTimer* TimerViews::next_alarm(const VoiceState& v, uint32_t now_ms, double within_s) {
  const double now = v.server_now(now_ms);
  if (now <= 0) return nullptr;
  const VoiceTimer* best = nullptr;
  for (const VoiceTimer& t : v.timers()) {
    if (!t.alarm() || t.ringing || t.ends_at <= now || t.ends_at - now > within_s) continue;
    if (best == nullptr || t.ends_at < best->ends_at) best = &t;
  }
  return best;
}

void TimerViews::open(const std::string& focus, uint32_t now_ms, uint32_t open_ms) {
  focus_ = focus;
  opened_ = true;
  touch_ms_ = now_ms;
  open_ms_ = open_ms;
}

void TimerViews::show(const std::string& focus, const std::string& reason, uint32_t now_ms) {
  if (reason == "set") {
    open(focus, now_ms, kSetMs);
  } else {
    idle_minimised_ = false;
    open(focus, now_ms, kOpenMs);
  }
}

void TimerViews::open_rings(uint32_t now_ms) {
  rings_opened_ = true;
  touch_ms_ = now_ms;
}

void TimerViews::minimise(uint32_t now_ms) {
  (void)now_ms;
  idle_minimised_ = true;  // over idle, it stays down until the page leaves idle (set_idle)
  opened_ = false;
  focus_.clear();
}

bool TimerViews::cancel_tap(const std::string& id, uint32_t now_ms) {
  touch_ms_ = now_ms;
  if (!armed_id_.empty() && armed_id_ == id && now_ms - armed_ms_ < kArmMs) {
    armed_id_.clear();
    return true;
  }
  armed_id_ = id;
  armed_ms_ = now_ms;
  return false;
}

std::string TimerViews::armed(uint32_t now_ms) const {
  return !armed_id_.empty() && now_ms - armed_ms_ < kArmMs ? armed_id_ : std::string();
}

void TimerViews::update(const VoiceState& v, uint32_t now_ms) {
  const std::vector<ShownRing> now_rings = rings(v);
  const double server_now = v.server_now(now_ms);
  // A ring that is gone after ringing (nearly) its whole time ran out with nobody there: missed.
  for (const Seen& s : ringing_) {
    const bool still = std::any_of(now_rings.begin(), now_rings.end(), [&](const ShownRing& r) { return r.id == s.id; });
    if (still || server_now <= 0 || !v.link_up()) continue;  // with the link down, rings elsewhere just vanish
    if (server_now - s.ends_at >= s.ring_max - 15.0) {
      missed_.erase(std::remove_if(missed_.begin(), missed_.end(), [&](const MissedRing& m) { return m.id == s.id; }),
                    missed_.end());
      missed_.push_back(MissedRing{s.id, s.name, s.ends_at, now_ms + kMissedMs});
    }
  }
  ringing_.clear();
  for (const auto& r : now_rings) {
    ringing_.push_back(Seen{r.id, r.name, r.ends_at, r.alarm() ? kAlarmRingMaxS : kTimerRingMaxS});
  }
  missed_.erase(std::remove_if(missed_.begin(), missed_.end(),
                               [&](const MissedRing& m) { return static_cast<int32_t>(now_ms - m.until_ms) >= 0; }),
                missed_.end());
  if (now_rings.empty()) {
    rings_opened_ = false;
    rings_seen_.clear();
  }
  if (!focus_.empty()) {
    const auto run = running(v);
    if (std::none_of(run.begin(), run.end(), [&](const VoiceTimer* t) { return t->id == focus_; })) focus_.clear();
  }
  if (opened_ && running(v).empty()) opened_ = false;
  // A turn the person started covers the view: its time counts from the turn's end (asked by voice, it opens
  // while the answer is said).
  if (opened_ && v.turn_active() && !v.alert_turn() && now_ms - touch_ms_ < open_ms_) touch_ms_ = now_ms;
  // Its time is up: the view closes, and its focus goes with it (the idle view after a timer was just set shows
  // every timer, not that one, #87).
  if (opened_ && !opened(now_ms)) {
    opened_ = false;
    focus_.clear();
  }
}

void TimerViews::set_idle(bool idle) {
  if (!idle) idle_minimised_ = false;
}

void TimerViews::dismiss_missed(const std::string& id) {
  missed_.erase(std::remove_if(missed_.begin(), missed_.end(), [&](const MissedRing& m) { return m.id == id; }),
                missed_.end());
}

TimerScreen TimerViews::screen(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell) const {
  return screen_(v, now_ms, idle, dark, doorbell, true);
}

bool TimerViews::timers_up(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell) const {
  return screen_(v, now_ms, idle, dark, doorbell, false) == TimerScreen::Timers;
}

TimerScreen TimerViews::screen_(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell,
                                bool turn) const {
  // A turn the person started covers everything here; the server's alert turn (for a ring) does not.
  if (turn && v.turn_active() && !v.alert_turn()) return TimerScreen::None;
  const std::vector<ShownRing> rs = rings(v);
  if (!rs.empty()) {
    const bool own = std::any_of(rs.begin(), rs.end(), [](const ShownRing& r) { return r.own; });
    // The doorbell is above a ringing alarm or timer; a ring chip shows on it.
    if ((!doorbell || rings_opened_) && (own || !dark || rings_opened_)) return TimerScreen::Ringing;
  }
  if (running(v).empty()) return TimerScreen::None;
  if (doorbell) return TimerScreen::None;
  if (opened(now_ms)) return TimerScreen::Timers;
  if (idle && !idle_minimised_) return TimerScreen::Timers;
  return TimerScreen::None;
}

bool TimerViews::wakes(const VoiceState& v, uint32_t now_ms, bool idle, bool dark, bool doorbell) const {
  if (screen(v, now_ms, idle, dark, doorbell) != TimerScreen::Ringing) return false;
  const std::vector<ShownRing> rs = rings(v);
  return rings_opened_ || std::any_of(rs.begin(), rs.end(), [](const ShownRing& r) { return r.own; });
}

const std::vector<std::string>& ChipOrder::order(const std::vector<std::string>& present) {
  seen_.erase(std::remove_if(seen_.begin(), seen_.end(),
                             [&](const std::string& k) {
                               return std::find(present.begin(), present.end(), k) == present.end();
                             }),
              seen_.end());
  for (const auto& k : present) {
    if (std::find(seen_.begin(), seen_.end(), k) == seen_.end()) seen_.push_back(k);
  }
  return seen_;
}
