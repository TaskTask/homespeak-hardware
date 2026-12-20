// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

// When the voice link counts as dead (board/voice_link.cpp).
//
// Why: arduinoWebSockets' heartbeat (enableHeartbeat(15000, 5000, 2)) wants a pong within 5 s of each ping. On a
// slow link the pong waits behind whatever the server sent before it: voice_dev (RSSI about -75) loses a quarter of
// its 1400-byte Wi-Fi frames, so a 40 KB doorbell frame took about 20 s to arrive (TCP retransmits, a congestion
// window of 1 or 2), two pongs were late, and the screen closed a link that was slow, not dead, about every 25 s
// while the doorbell page was up (2026-12-16, Homespeak protocol 2).
//
// So: a ping every kLinkPingMs, and the link is dead only when nothing at all (a pong, a ping, a text or binary
// message) has come from the server for kLinkDeadMs. The server pings every 10 s, so a live link is never quiet
// that long, however slow it is.
constexpr uint32_t kLinkPingMs = 15UL * 1000UL;
constexpr uint32_t kLinkDeadMs = 45UL * 1000UL;

class LinkLiveness {
 public:
  LinkLiveness(uint32_t ping_ms = kLinkPingMs, uint32_t dead_ms = kLinkDeadMs) : ping_ms_(ping_ms), dead_ms_(dead_ms) {}

  // The link came up: it counts as heard now, and the first ping is due kLinkPingMs later.
  void connected(uint32_t now_ms) {
    heard_ms_ = now_ms;
    pinged_ms_ = now_ms;
  }
  // Anything arrived from the server.
  void heard(uint32_t now_ms) { heard_ms_ = now_ms; }
  // True once every ping_ms; the caller sends the ping.
  bool ping_due(uint32_t now_ms) {
    if (now_ms - pinged_ms_ < ping_ms_) return false;
    pinged_ms_ = now_ms;
    return true;
  }
  bool dead(uint32_t now_ms) const { return now_ms - heard_ms_ >= dead_ms_; }
  uint32_t quiet_ms(uint32_t now_ms) const { return now_ms - heard_ms_; }

 private:
  uint32_t ping_ms_;
  uint32_t dead_ms_;
  uint32_t heard_ms_ = 0;
  uint32_t pinged_ms_ = 0;
};
