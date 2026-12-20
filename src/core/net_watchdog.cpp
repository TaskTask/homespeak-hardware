// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/net_watchdog.h"

NetWatchdog::Action NetWatchdog::update(bool online, uint32_t now_ms) {
  if (online) {
    offline_ = false;
    return Action::kNone;
  }
  if (!offline_) {
    offline_ = true;
    since_ms_ = now_ms;
    last_action_ms_ = now_ms;
    return Action::kNone;
  }
  if (now_ms - since_ms_ >= restart_ms_) return Action::kRestart;
  if (now_ms - last_action_ms_ >= reconnect_ms_) {
    last_action_ms_ = now_ms;
    return Action::kReconnectWifi;
  }
  return Action::kNone;
}
