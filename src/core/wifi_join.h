// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

// How the screens pick an access point (board/net.cpp).
//
// Why: Arduino's WiFi.begin() defaults to a fast scan, which joins the first AP with the SSID it finds scanning up
// from channel 1, not the strongest. The spare 4.3" (nightstand-d1b804) spent a night on a channel 1 AP at -76 dBm
// with the Kitchen AP on channel 6 much closer (UniFi, 2026-12-18/19). An all-channel scan sorted by signal costs
// about a second more per join and picks the strongest AP; nothing ties the screen to one AP (no BSSID lock).
// Modem sleep stays off (board/net.cpp): waking the radio adds latency and once ran internal RAM dry.
enum class WifiScan { kFast, kAllChannels };
enum class WifiSort { kBySignal, kBySecurity };

struct WifiJoin {
  WifiScan scan;
  WifiSort sort;
  bool modem_sleep;
};

constexpr WifiJoin kWifiJoin{WifiScan::kAllChannels, WifiSort::kBySignal, false};
