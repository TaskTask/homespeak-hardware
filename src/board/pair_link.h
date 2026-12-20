// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Pairing with Homespeak (docs/pairing.md; core/pairing.h has the messages): on its own task, like the voice link.
// Finds the server (mDNS, or the typed URL), reads its certificate, checks it against the advert's pin (or the typed
// pin), and opens wss://<server>/v1/pair with that certificate as the only trust anchor. The server's messages come
// back to the main task through pair_loop; the main task decides what to show and when to stop.
#include <cstdint>
#include <string>
#include <string_view>

#include "core/panel_config.h"

enum class PairPhase {
  Searching,    // browsing mDNS for _homespeak._tcp
  Connecting,   // found (or typed): reading the certificate, opening /v1/pair
  Linked,       // the pair link is up; waiting for pair.code / approval
  Unreachable,  // the server doesn't answer; retrying
  BadPin,       // the certificate isn't the one the advert (or the typed pin) names: not connecting
  Paused,       // stopped by pair_pause (an answer came, or a refusal); pair_retry starts again
};

// The server being paired with: from its advert or the typed URL, and the certificate it presented.
struct PairServer {
  std::string host;  // literal address
  uint16_t port = 8766;
  std::string name;    // the advert's name, or the typed host
  std::string sha256;  // the certificate's SHA-256 (64 hex) once read; empty before
  bool typed = false;
};

// hello is the pair hello to send on every connect (core/pairing.h pair_hello).
void pair_begin(const PanelConfig& cfg, const std::string& hello);
PairPhase pair_phase();
PairServer pair_server();  // a copy, under the lock
// Main task: hands each text message from the server to on_message.
void pair_loop(void (*on_message)(std::string_view));
// Close the link and wait (after pair.ok, a rejection, an expiry or a refusal), so no new request is made by itself.
void pair_pause();
// Search (or connect to the typed server) again from the start.
void pair_retry();
