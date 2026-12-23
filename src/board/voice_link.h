// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// WebSocket link to the voice server (nightstand-voice), on its own task like MQTT, so the UI loop
// never waits on the network. Optional: without a voice URL in the settings nothing starts.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/panel_config.h"

// Starts the link task if the config has a voice link: the typed server and token, or else the server this screen
// paired with (core/pairing.h voice_link_settings). Connects as wss://host:port/v1/screen?name=<panel or paired
// screen> (or ws:// for a plain URL) with the token as a Bearer token, sends hello{proto, fw} first, and
// reconnects while down, backing off from 2 s to 60 s with jitter (core/link_retry.h); a lost link never restarts the
// board. For wss:// only the certificate whose SHA-256 is the pin is accepted
// (voice_pin_for, or the paired pin), checked in the handshake before the token is sent. A paired screen first looks
// for Homespeak's advert and follows it to a new address if the advert carries the same pin.
// screen_p2: the screen also speaks screen protocol 2 (core/p2.h) on this link: the hello says so, and binary
// frames are passed both ways (voice_poll_binary, voice_send_binary).
void voice_begin(const PanelConfig& cfg, const char* fw, bool screen_p2 = false);
// One line for the settings page: URL, up/down, TLS pin state, the task's unused stack.
std::string voice_status();
// Stops the link for good (until reboot): the server speaks another protocol major.
void voice_halt(const char* why);
bool voice_enabled();
// voice_halt() was called: the link stays down until an update.
bool voice_halted();
// Before a deliberate restart: has the link task close its TLS session and park, waiting up to timeout_ms.
// Restarting mid-close (esp_restart() stops Wi-Fi, the task starts closing on core 0 as the core is reset) left
// the restart hanging until the RTC watchdog reset the board (rst:0x10 RTCWDT_RTC_RST, docs/ota-rollback.md).
void voice_stop_for_restart(uint32_t timeout_ms = 1500);
bool voice_link_up();
// The server presented a certificate other than the pinned one (it stays unconnected). For a paired screen this
// means pairing again (main shows it); it is never re-trusted silently.
bool voice_pin_mismatch();
// Homespeak refused this screen's token (HTTP 401 on the /v1/screen handshake, kRefusalsToReport times in a row):
// it was revoked, or the device removed (a revoke first closes the link with 4004, which the WebSocket library
// doesn't pass on; the reconnect then gets the 401). Never set by timeouts or network errors. A paired screen then
// offers to pair again (main shows it).
bool voice_token_refused();
// Main task: delivers received messages to on_message, and link up/down changes to on_link.
void voice_loop(void (*on_message)(std::string_view), void (*on_link)(bool up));
// Where a firmware download from Homespeak goes (core/fw_offer.h): the link's own address, port, pinned certificate
// (PEM) and bearer header. False unless the link is wss:// with the pin checked and up: an update never comes over
// plain ws:// or from a server whose certificate wasn't the pin.
struct VoiceFetchTarget {
  std::string addr;
  uint16_t port = 0;
  std::string ca_pem;
  std::string auth;  // "Authorization: Bearer ..."
};
bool voice_fetch_target(VoiceFetchTarget* out);
// Queues a message for the server; dropped while the link is down (a tap must not fire after an outage).
void voice_send(const std::string& msg);
// Main task: hands each binary frame received since the last call to on_binary (the bytes are in PSRAM and freed
// after the call), oldest first.
void voice_poll_binary(void (*on_binary)(const uint8_t* p, size_t n));
// Queues a binary frame for the server; dropped while the link is down.
void voice_send_binary(const std::string& msg);
