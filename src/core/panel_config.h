// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <optional>
#include <string>

// The Homespeak server this screen paired with (core/pairing.h), kept in NVS apart from the typed settings. Empty
// until paired; set only from Homespeak's pair.ok, and cleared by "Pair again" (never replaced silently).
struct PairedServer {
  std::string url;     // wss://<address>:<port> it paired over (refreshed from the advert while the pin matches)
  std::string token;   // the per-device token from pair.ok
  std::string pin;     // the full certificate pin from pair.ok: 64 lower-case hex digits
  std::string name;    // the server's name from its advert ("Homespeak"), for the screens
};
// True when every field a paired link needs is present and well-formed.
bool paired_valid(const PairedServer& p);

// Whether this build has MQTT (protocol 1.0) at all: NS_P2_ONLY leaves it out (docs/pairing.md).
#if defined(NS_P2_ONLY)
inline constexpr bool kHasMqtt = false;
#else
inline constexpr bool kHasMqtt = true;
#endif

// Whether this build can find Homespeak (mDNS) and pair with it. NS_NO_PAIRING leaves it out (about 40 KB): the
// default CrowPanel build (the lab wall, 4 MB flash, protocol 1) has no use for it; its NS_P2_ONLY build pairs.
#if defined(NS_NO_PAIRING) && !defined(NS_P2_ONLY)
inline constexpr bool kHasPairing = false;
#else
inline constexpr bool kHasPairing = true;
#endif

// Everything per-device. Nothing here is compiled in; it is set through the portal.
struct PanelConfig {
  std::string wifi_ssid, wifi_pass, mqtt_host;
  uint16_t mqtt_port = 1883;
  std::string mqtt_user, mqtt_pass, panel;
  std::string tz = "PST8PDT,M3.2.0,M11.1.0";
  std::string admin_pass;  // digest-auth password for the LAN settings, OTA and screenshot pages
  // panel: the NSPanel add-on's panel name, only for MQTT (protocol 1.0): its topics are cmnd/<panel>/... It is not
  // the screen's identity, which is its device ID (board/device_id.h) and never configured.
  // Voice assistant / Homespeak (optional). Empty URL = no typed server. The screen connects as its device ID.
  std::string voice_url;    // wss://host:8766 of the voice server (ws://host:8765 while the server allows plain)
  std::string voice_token;  // this screen's device token (a DEVICE_TOKENS entry named with its device ID)
  std::string voice_tile = "sound";  // the home tile right of the clock: "sound" (sleep sound) or "mute"
  // A greeting when the room comes alive (core/greeting.h): off unless turned on here, per screen.
  bool greeting = false;
  std::string voice_pin;    // for wss://: the server certificate's SHA-256; blank = the live server's (kVoiceDefaultPin)
  PairedServer paired;      // set by pairing, not by the form
};

// The pin to check for a wss:// voice server: the settings' pin, or the live server's when blank.
// Nullopt for ws:// or an unusable pin.
std::optional<std::string> voice_pin_for(const PanelConfig& c);

// Returns an error message, or nullopt when the config is usable. Wi-Fi and the admin password are
// always required; MQTT host and panel name may both be left blank (the screen then finds Homespeak and pairs,
// core/pairing.h); an MQTT host needs the panel name (a panel name alone is ignored). A voice server URL without a token (and without MQTT) is the
// server to pair with. The paired server is not checked here
// (config_load drops a damaged one).
std::optional<std::string> validate(const PanelConfig& c);

// True once MQTT and the panel name are set (never in an NS_P2_ONLY build). The panel UI also runs on a paired or
// typed voice link without MQTT (plan_runs_panel in core/pairing.h).
bool config_complete(const PanelConfig& c);

// What a fresh OTA image must reach before it is confirmed (core/ota_guard.h holds it there for a minute):
// MQTT when it is configured; on a voice screen (voice configured, typed or paired) also the voice link; a board
// that runs no panel yet (still pairing) only Wi-Fi, so it must not roll back.
bool ota_image_healthy(const PanelConfig& c, bool wifi_up, bool mqtt_up, bool voice_on = false,
                       bool voice_up = false);

std::string send_topic(const PanelConfig& c);  // cmnd/<panel>/CustomSend
std::string recv_topic(const PanelConfig& c);  // tele/<panel>/RESULT
std::string lwt_topic(const PanelConfig& c);   // tele/<panel>/LWT
std::string image_topic(const PanelConfig& c);  // cmnd/<panel>/Image: the doorbell camera's JPEG frames (core/doorbell.h)

// A blank password in the settings form keeps the stored one, except that the
// Wi-Fi password is dropped when the SSID changes, the MQTT password when the
// host changes, and the voice token when the voice server URL changes (except a move of the same host to
// wss://, which only adds TLS).
PanelConfig merge_form(const PanelConfig& stored, const PanelConfig& form);

// The SoftAP setup portal is open to anyone who can see the screen's passphrase,
// so it never shows or reuses stored secrets.
enum class FormMode { Setup, Authenticated };

// What the setup form may be prefilled with: stored settings minus every password.
PanelConfig setup_form_model(const PanelConfig& stored);

// Setup mode takes the form as entered; only the authenticated LAN form applies
// merge_form's blank-keeps-stored rules.
PanelConfig apply_form(FormMode mode, const PanelConfig& stored, const PanelConfig& form);

// Random 8-character WPA2 passphrase for the setup SoftAP (lowercase letters and
// digits, without the look-alikes 0/1/l/o).
std::string make_ap_passphrase(uint32_t (*rnd)());
