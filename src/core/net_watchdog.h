// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

#include "core/backoff.h"

// Recovery for a board that stays off its server (net task, board/net.cpp): MQTT, or for a screen without a broker
// its Homespeak link (core/net_health.h).
//
// Why rejoin: voice_dev (a893733, 2026-12-14 20:44 PST) lost the network after a page change and never came back:
// WiFi.status() kept reporting connected while every DNS lookup and TLS connect failed, so the net task never
// reconnected Wi-Fi and only retried MQTT, every 10 s, for hours. Arduino's auto-reconnect only acts on a
// disconnect event, which never came. So, off the server for kNetReconnectMs: drop Wi-Fi and join again, so DHCP
// and DNS start over; and again after a wait that doubles up to kNetRejoinMaxMs, with jitter.
//
// Why never restart: this watchdog used to restart the board after 15 minutes off. A Homespeak restart, an upgrade
// or a server that is down for the night then rebooted every screen every 15 minutes: the clock, the page, the
// alarms and timers gone each time, and a restart lights a dark bedroom (2026-12-22, Ryan: "a server disconnect or
// restart must never make a device reboot"). The board can't tell a server that is down from a stack that is
// wedged, and a restart doesn't bring a server back, so it keeps its local state, shows offline and keeps trying.
// A hang on the board itself is still caught by the task watchdog (board/loop_wdt.h).
constexpr uint32_t kNetReconnectMs = 3UL * 60UL * 1000UL;
constexpr uint32_t kNetRejoinMaxMs = 30UL * 60UL * 1000UL;
constexpr uint8_t kNetRejoinJitterPct = 20;

class NetWatchdog {
 public:
  // There is no restart action: see above.
  enum class Action { kNone, kReconnectWifi };

  NetWatchdog(uint32_t reconnect_ms = kNetReconnectMs, uint32_t max_ms = kNetRejoinMaxMs,
              uint8_t jitter_pct = kNetRejoinJitterPct)
      : backoff_(reconnect_ms, max_ms, jitter_pct) {}

  // Call often. online: on the server (MQTT, or the Homespeak link), or for a board with neither, Wi-Fi.
  // random: any random 32-bit number (esp_random()), for the jitter.
  Action update(bool online, uint32_t now_ms, uint32_t random = 0);

  // How long the board has been off, 0 while online.
  uint32_t offline_ms(uint32_t now_ms) const { return offline_ ? now_ms - since_ms_ : 0; }
  // Rejoins since the board went off.
  uint32_t rejoins() const { return backoff_.attempts() > 0 ? backoff_.attempts() - 1 : 0; }

 private:
  Backoff backoff_;
  bool offline_ = false;
  uint32_t since_ms_ = 0;
  uint32_t last_action_ms_ = 0;
  uint32_t wait_ms_ = 0;
};
