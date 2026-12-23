// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

#include "core/backoff.h"

// When the voice link (board/voice_link.cpp) tries to reach Homespeak again.
//
// Why: the link retried on arduinoWebSockets' fixed 5 s timer, so every screen hit a restarting Homespeak in step,
// every 5 s, for as long as it was down. Now each try is scheduled here: the wait doubles from kLinkRetryBaseMs up to
// kLinkRetryMaxMs, with jitter, and starts again from the base once a link has stayed up kLinkStableMs (a server
// that takes the link and drops it at once keeps backing off). A token Homespeak refused waits at least
// kLinkRefusedMs. Wi-Fi coming back starts over from the base.
//
// The library still runs each attempt; the voice task lets it try only when due() says so (its own reconnect timer
// is set out of reach between tries).
constexpr uint32_t kLinkRetryBaseMs = 2000;
constexpr uint32_t kLinkRetryMaxMs = 60000;
constexpr uint8_t kLinkRetryJitterPct = 25;
constexpr uint32_t kLinkStableMs = 30000;
constexpr uint32_t kLinkRefusedMs = 60000;

class LinkRetry {
 public:
  LinkRetry(uint32_t base_ms = kLinkRetryBaseMs, uint32_t max_ms = kLinkRetryMaxMs,
            uint8_t jitter_pct = kLinkRetryJitterPct, uint32_t stable_ms = kLinkStableMs)
      : backoff_(base_ms, max_ms, jitter_pct), stable_ms_(stable_ms) {}

  // Try at once (the task started, or Wi-Fi came back).
  void start_over(uint32_t now_ms) {
    backoff_.reset();
    up_ = false;
    next_ms_ = now_ms;
  }
  bool due(uint32_t now_ms) const { return !up_ && static_cast<int32_t>(now_ms - next_ms_) >= 0; }
  // A connect attempt was made now. refused: Homespeak refuses this screen's token.
  void attempted(uint32_t now_ms, uint32_t random, bool refused = false) {
    uint32_t wait = backoff_.next(random);
    if (refused && wait < kLinkRefusedMs) wait = kLinkRefusedMs;
    next_ms_ = now_ms + wait;
  }
  void connected(uint32_t now_ms) {
    up_ = true;
    up_since_ms_ = now_ms;
  }
  void disconnected(uint32_t now_ms, uint32_t random, bool refused = false) {
    if (up_ && now_ms - up_since_ms_ >= stable_ms_) backoff_.reset();
    up_ = false;
    attempted(now_ms, random, refused);
  }
  uint32_t wait_ms(uint32_t now_ms) const { return due(now_ms) ? 0 : next_ms_ - now_ms; }
  uint32_t tries() const { return backoff_.attempts(); }

 private:
  Backoff backoff_;
  uint32_t stable_ms_;
  bool up_ = false;
  uint32_t up_since_ms_ = 0;
  uint32_t next_ms_ = 0;
};
