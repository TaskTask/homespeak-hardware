// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/net_watchdog.h"

NetWatchdog::Action NetWatchdog::update(bool online, uint32_t now_ms, uint32_t random) {
  if (online) {
    offline_ = false;
    backoff_.reset();
    return Action::kNone;
  }
  if (!offline_) {
    offline_ = true;
    since_ms_ = now_ms;
    last_action_ms_ = now_ms;
    backoff_.reset();
    wait_ms_ = backoff_.next(random);
    return Action::kNone;
  }
  if (now_ms - last_action_ms_ >= wait_ms_) {
    last_action_ms_ = now_ms;
    wait_ms_ = backoff_.next(random);
    return Action::kReconnectWifi;
  }
  return Action::kNone;
}
