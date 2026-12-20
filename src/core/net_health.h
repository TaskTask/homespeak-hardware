// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

// What "online" means for the net watchdog (core/net_watchdog.h, board/net.cpp).
//
// Why: the 7-inch screen (nightstand-a884fc) sat on Wi-Fi for 15 hours with no Homespeak link (2026-12-19 22:34 to
// 2026-12-20 13:28; UniFi showed it associated the whole time). A paired screen has no MQTT, so the watchdog only
// saw "Wi-Fi up" and never rejoined or restarted. Its link to Homespeak is all it has, so it counts.
struct NetHealth {
  bool wifi = false;      // WiFi.status() == WL_CONNECTED
  bool has_mqtt = false;  // a broker is configured (and the build has MQTT)
  bool mqtt_up = false;
  // The voice link should be up: it is configured and started, and not stopped for a reason that rejoining Wi-Fi or
  // restarting can't fix (a refused token or a certificate that doesn't match the pin: pairing again fixes those;
  // a server on another protocol major: an update fixes that).
  bool voice_expected = false;
  bool voice_up = false;
};

// A board with a broker is online while MQTT is up (its voice link, if any, is an extra on top: the pages still work
// without it). A board without one is online while Wi-Fi is up and, when its voice link is expected, that link too.
inline bool net_online(const NetHealth& h) {
  if (h.has_mqtt) return h.mqtt_up;
  if (!h.wifi) return false;
  return !h.voice_expected || h.voice_up;
}
