// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

// Exponential backoff with jitter, for every retry that waits on Homespeak or the network (the voice link's
// reconnect, the Wi-Fi rejoin of core/net_watchdog.h).
//
// Why: a Homespeak restart dropped every screen at the same moment, and each retried on the same fixed 5 s, so they
// all came back in step against a server still starting up. The wait doubles from base_ms up to max_ms, and each
// wait is moved by up to jitter_pct either way, from a random number the caller supplies (esp_random() on the board),
// so the screens spread out and the code stays testable.
class Backoff {
 public:
  Backoff(uint32_t base_ms, uint32_t max_ms, uint8_t jitter_pct = 20)
      : base_ms_(base_ms), max_ms_(max_ms < base_ms ? base_ms : max_ms), jitter_pct_(jitter_pct > 50 ? 50 : jitter_pct) {}

  // The wait before the next try; each call doubles the one after it, up to max_ms (before jitter).
  uint32_t next(uint32_t random) {
    const uint32_t wait = peek();
    current_ = wait >= max_ms_ / 2 ? max_ms_ : wait * 2;
    ++attempts_;
    return jitter(wait, random);
  }
  // A try worked: the next wait is base_ms again.
  void reset() {
    current_ = 0;
    attempts_ = 0;
  }
  uint32_t attempts() const { return attempts_; }
  // The wait next() would give before jitter.
  uint32_t peek() const { return current_ == 0 ? base_ms_ : current_; }

 private:
  uint32_t jitter(uint32_t wait, uint32_t random) const {
    const uint32_t span = static_cast<uint32_t>(static_cast<uint64_t>(wait) * jitter_pct_ / 100);
    if (span == 0) return wait;
    const uint64_t w = static_cast<uint64_t>(wait) - span + random % (2ULL * span + 1);
    return w > 0xFFFFFFFFULL ? 0xFFFFFFFFu : static_cast<uint32_t>(w);
  }

  uint32_t base_ms_;
  uint32_t max_ms_;
  uint8_t jitter_pct_;
  uint32_t current_ = 0;  // 0: no try yet (the next wait is base_ms)
  uint32_t attempts_ = 0;
};
