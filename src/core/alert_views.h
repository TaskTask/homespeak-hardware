// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// What the screen does with text alerts (Homespeak docs/ux/2026-12-20-screen-builtins.md section 3, D105), from
// VoiceState's notices and what the person did. Portable: no LVGL or Arduino, unit tested natively.
//
//   - urgent: takes over until Got it or its expiry, above everything (the doorbell, rings and a voice turn too);
//     it lights a dark room.
//   - normal: takes over for 60 s from when it came, then waits as a chip; in a dark room only the chip.
//   - info: a chip only.
//   - a banner (`show: banner`, Homespeak #185): a strip over whatever page is up for its show_s (15 s when not
//     given) from when it came, gone at a tap; never full screen, never a chip, no Got it.
//   A tap on a chip opens that alert (15 s from the last touch, or until minimised).
#include <cstdint>
#include <string>
#include <vector>

#include "core/voice_state.h"

class AlertViews {
 public:
  static constexpr uint32_t kNormalMs = 60000;  // a normal alert's takeover
  static constexpr uint32_t kOpenMs = 15000;    // an alert opened from its chip goes back this long after a touch
  static constexpr uint32_t kBannerMs = 15000;  // a banner with no show_s

  // The alerts up and not expired, in the order they came.
  static std::vector<const VoiceNotice*> up(const VoiceState& v, uint32_t now_ms);

  // Call each frame: notes when each alert came (for normal's 60 s) and forgets what is gone.
  void update(const VoiceState& v, uint32_t now_ms);
  // A tap on an alert's chip.
  void open(const std::string& id, uint32_t now_ms);
  // A finger on the alert: its 15 s start again.
  void touch(uint32_t now_ms) { touch_ms_ = now_ms; }
  // Minimise (a normal or info alert): back into its chip.
  void minimise();

  // The urgent alert that takes over (the first that came), or nullptr.
  const VoiceNotice* urgent(const VoiceState& v, uint32_t now_ms) const;
  // A normal alert in its first 60 s (not in a dark room), or one opened from its chip; nullptr if none.
  const VoiceNotice* shown(const VoiceState& v, uint32_t now_ms, bool dark) const;
  // The chips: every alert up that isn't the one full screen (`full`, may be nullptr), and isn't a banner.
  static std::vector<const VoiceNotice*> chips(const VoiceState& v, uint32_t now_ms, const VoiceNotice* full);
  // The banner to show now: the newest one up, in its show_s, not dismissed; nullptr if none.
  const VoiceNotice* banner(const VoiceState& v, uint32_t now_ms) const;
  // A tap on the banner: gone here (the server closes it at its time; other screens keep theirs).
  void dismiss(const std::string& id);

 private:
  struct Seen {
    std::string id;
    uint32_t at_ms = 0;
  };
  std::vector<Seen> seen_;
  std::vector<std::string> minimised_;
  std::vector<std::string> dismissed_;
  std::string opened_;
  uint32_t touch_ms_ = 0;
  bool is_minimised(const std::string& id) const;
};
