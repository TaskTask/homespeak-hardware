#pragma once
// WebSocket link to the voice server (nightstand-voice), on its own task like MQTT, so the UI loop
// never waits on the network. Optional: without a voice URL in the settings nothing starts.
#include <string>
#include <string_view>

#include "core/panel_config.h"

// Starts the link task if cfg.voice_url is set. Connects as wss://host:port/v1/screen?name=<panel> (or
// ws:// for a plain URL) with the voice token as a Bearer token, sends hello{proto, fw} first, and
// reconnects every 5 s while down. For wss:// only the certificate whose SHA-256 is the pin is accepted
// (voice_pin_for), checked in the handshake before the token is sent.
void voice_begin(const PanelConfig& cfg, const char* fw);
// One line for the settings page: URL, up/down, TLS pin state, the task's unused stack.
std::string voice_status();
// Stops the link for good (until reboot): the server speaks another protocol major.
void voice_halt(const char* why);
bool voice_enabled();
// Before a deliberate restart: has the link task close its TLS session and park, waiting up to timeout_ms.
// Restarting mid-close (esp_restart() stops Wi-Fi, the task starts closing on core 0 as the core is reset) left
// the restart hanging until the RTC watchdog reset the board (rst:0x10 RTCWDT_RTC_RST, docs/ota-rollback.md).
void voice_stop_for_restart(uint32_t timeout_ms = 1500);
bool voice_link_up();
// Main task: delivers received messages to on_message, and link up/down changes to on_link.
void voice_loop(void (*on_message)(std::string_view), void (*on_link)(bool up));
// Queues a message for the server; dropped while the link is down (a tap must not fire after an outage).
void voice_send(const std::string& msg);
