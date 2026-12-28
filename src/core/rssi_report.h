// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// When to send the Wi-Fi signal (protocol 2 `sensor`): a move of 3 dBm or more, at most every 30 s, and every
// 5 min regardless. RSSI jitters by a dB or two from one read to the next; that is not worth a message.
class RssiReport {
 public:
  bool should_publish(int dbm, uint32_t now_ms) {
    const uint32_t since = now_ms - last_ms_;
    const int moved = dbm > last_ ? dbm - last_ : last_ - dbm;
    const bool go = !sent_ || since >= kPeriodMs || (moved >= kStepDb && since >= kMinGapMs);
    if (go) {
      sent_ = true;
      last_ = dbm;
      last_ms_ = now_ms;
    }
    return go;
  }
  void reset() { sent_ = false; }

 private:
  static constexpr uint32_t kPeriodMs = 300000;
  static constexpr uint32_t kMinGapMs = 30000;
  static constexpr int kStepDb = 3;
  bool sent_ = false;
  int last_ = 0;
  uint32_t last_ms_ = 0;
};
