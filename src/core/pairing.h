// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Finding Homespeak and pairing with it (docs/pairing.md; Homespeak's docs/protocol.md, "Pairing").
//
// A screen with only Wi-Fi set browses mDNS for _homespeak._tcp, connects with no token to wss://<server>/v1/pair,
// shows the 6-digit code and the server's short certificate pin, and waits for someone to approve it on Homespeak's
// Devices page. Homespeak then sends a per-device token and the full pin, which the screen keeps in NVS
// (PanelConfig::paired); from then on it connects to /v1/screen with that token, and only to that certificate.
//
// Everything here is portable (no Arduino): the messages, the advert's TXT record, the pin checks and which link a
// config runs.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

struct PanelConfig;
struct PairedServer;

// A _homespeak._tcp advert: the address the screen connects to (a literal IPv4 address), the port (wss://), the
// first 16 hex digits of the certificate's SHA-256 and the server's name.
struct HomespeakAdvert {
  std::string host;
  uint16_t port = 8766;
  std::string pin16;  // lower case
  std::string name;
};

// Checks an advert's TXT values: v must be 1 and pin 16 hex digits (any case). Nullopt otherwise. A missing name
// becomes "Homespeak".
std::optional<HomespeakAdvert> parse_advert(std::string_view host, uint16_t port, std::string_view v,
                                            std::string_view pin, std::string_view name);

// A certificate pin as lower-case hex, either the 16-digit short form (the advert's) or the full 64; colons, spaces
// and either case are accepted. Nullopt for anything else.
std::optional<std::string> normalize_pin_prefix(std::string_view pin);

// True when the certificate whose SHA-256 is `sha256_hex` (64 lower-case hex digits) is the one `want` names: the
// full pin, or the advert's 16-digit prefix.
bool pin_matches(std::string_view sha256_hex, std::string_view want);

// The short pin as shown on the screen and on Homespeak's Devices page: the first 16 hex digits in groups of four,
// "577f ea77 3c74 f5fa".
std::string short_pin_display(std::string_view pin);

// The screen's device ID from its Wi-Fi MAC: "nightstand-" and the last three bytes in lower-case hex,
// "nightstand-d1b804" (board/device_id.h). Never configured or stored. The Raspberry Pi screen app (src/linux) says
// "pi-": "pi-60fbc6".
std::string device_id_from_mac(const uint8_t mac[6], std::string_view prefix = "nightstand-");

// The pair link's hello: {"t":"hello","proto":{...},"hw":<id>,"kind":"display","fw":...,"name":<id>}. The device ID
// is both the hardware id and the suggested name: Homespeak connects the screen under that ID (pair.ok's screen must
// be it) and keeps any friendly name on its Devices page.
// model (optional, Homespeak 1.2): the hardware ("rpi-hdmi-1024x600"), so the Devices page can say what is asking.
std::string pair_hello(std::string_view fw, std::string_view device_id, std::string_view model = {});

// A message from the server on the pair link.
struct PairMessage {
  enum class Kind { None, Code, Ok, Rejected, Expired, Refused };
  Kind kind = Kind::None;
  std::string code;        // Code: 6 digits
  std::string pin;         // Code: the short pin (16 hex); Ok: the full pin (64 hex). Lower case.
  uint32_t expires_s = 0;  // Code
  std::string token;       // Ok
  std::string device;      // Ok: the logical device
  std::string screen;      // Ok: the name for /v1/screen?name= (empty if Homespeak gave no display slot); the screen
                           // accepts only its own device ID here
  std::string reason;      // Refused
};
// Unknown or malformed messages (and ping/pong) parse as Kind::None. A pair.code without a 6-digit code or a 16-hex
// pin, or a pair.ok without a token or a 64-hex pin, is None too: the screen keeps waiting rather than store junk.
PairMessage parse_pair_message(std::string_view json);

// Which link a config runs.
enum class LinkPlan {
  None,      // no voice link (MQTT only, like the lab wall), or nothing to pair with
  Typed,     // the typed voice server, URL and token (as before pairing existed)
  Paired,    // the server this screen paired with
  PairTyped, // pair with the typed server URL (no token typed)
  PairAgain, // pair again with the server it was paired with, only with that certificate (its token was refused)
  Discover,  // browse mDNS for Homespeak, then pair
};
// A typed URL always wins. A config with MQTT set and no voice link (the lab wall) never discovers or pairs: it runs
// exactly as before. Pairing is for screens that have no MQTT host and no typed token.
LinkPlan link_plan(const PanelConfig& c);

// A pairing whose token was dropped (refused by Homespeak, then Pair again) but whose server and pin are kept: the
// screen pairs again only with that certificate, at that address, so it is one approval on the Devices page.
bool pair_again_target(const PairedServer& p);

// True when the plan runs the panel UI (a link to draw from, or MQTT); false means the pairing screens.
bool plan_runs_panel(const PanelConfig& c);

// What the voice link connects with: the typed server and token, or the paired ones. Nullopt for no link (or a
// typed URL that doesn't parse). pin is the full pin for wss:// (typed, the live server's when blank, or paired),
// empty for ws://. Either way the screen connects as its device ID (/v1/screen?name=<device ID>).
struct VoiceLinkSettings {
  std::string url, token, pin;
  bool paired = false;
};
std::optional<VoiceLinkSettings> voice_link_settings(const PanelConfig& c);

// True when the WebSocket library's disconnect reason is an HTTP 401 answer to the upgrade ("WebSocket handshake
// failed - HTTP 401", or "HTTP 401"): the server read the token and said no. Timeouts, resets, TLS errors and other
// statuses are not.
bool disconnect_is_unauthorized(std::string_view reason);

// "wss://10.0.1.175:8766"
std::string homespeak_url(std::string_view host, uint16_t port);
