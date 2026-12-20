// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

// Recovery for a board that stays off MQTT (net task, board/net.cpp).
//
// Why: voice_dev (a893733, 2026-12-14 20:44 PST) lost the network after a page change and never came back:
// WiFi.status() kept reporting connected while every DNS lookup and TLS connect failed, so the net task never
// reconnected Wi-Fi and only retried MQTT, every 10 s, for hours. Arduino's auto-reconnect only acts on a
// disconnect event, which never came.
//
// Off MQTT for kNetReconnectMs (with a broker configured): drop Wi-Fi and join again, and again every
// kNetReconnectMs. Off MQTT for kNetRestartMs: restart the board, the one recovery that also clears a starved or
// wedged network stack. A broker that is down for longer than that restarts the screens every kNetRestartMs; they
// show offline either way.
constexpr uint32_t kNetReconnectMs = 3UL * 60UL * 1000UL;
constexpr uint32_t kNetRestartMs = 15UL * 60UL * 1000UL;

class NetWatchdog {
 public:
  enum class Action { kNone, kReconnectWifi, kRestart };

  NetWatchdog(uint32_t reconnect_ms = kNetReconnectMs, uint32_t restart_ms = kNetRestartMs)
      : reconnect_ms_(reconnect_ms), restart_ms_(restart_ms) {}

  // Call often. online: MQTT connected (or, for a board without a broker, always true).
  Action update(bool online, uint32_t now_ms);

  // How long the board has been off, 0 while online.
  uint32_t offline_ms(uint32_t now_ms) const { return offline_ ? now_ms - since_ms_ : 0; }

 private:
  uint32_t reconnect_ms_;
  uint32_t restart_ms_;
  bool offline_ = false;
  uint32_t since_ms_ = 0;
  uint32_t last_action_ms_ = 0;
};
