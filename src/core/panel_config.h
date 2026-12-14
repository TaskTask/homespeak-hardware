#pragma once
#include <cstdint>
#include <optional>
#include <string>

// Everything per-device. Nothing here is compiled in; it is set through the portal.
struct PanelConfig {
  std::string wifi_ssid, wifi_pass, mqtt_host;
  uint16_t mqtt_port = 1883;
  std::string mqtt_user, mqtt_pass, panel;
  std::string tz = "PST8PDT,M3.2.0,M11.1.0";
  std::string admin_pass;  // digest-auth password for the LAN settings, OTA and screenshot pages
  // Voice assistant (optional; nightstand-voice). Empty URL = no voice. The screen connects as `panel`.
  std::string voice_url;    // wss://host:8766 of the voice server (ws://host:8765 while the server allows plain)
  std::string voice_token;  // this screen's device token (voice-server token <panel>)
  std::string voice_tile = "sound";  // the home tile right of the clock: "sound" (sleep sound) or "mute"
  std::string voice_pin;    // for wss://: the server certificate's SHA-256; blank = the live server's (kVoiceDefaultPin)
};

// The pin to check for a wss:// voice server: the settings' pin, or the live server's when blank.
// Nullopt for ws:// or an unusable pin.
std::optional<std::string> voice_pin_for(const PanelConfig& c);

// Returns an error message, or nullopt when the config is usable. Wi-Fi and the admin password are
// always required; MQTT host and panel name may both be left blank (Wi-Fi only, finished later on the
// LAN settings page), but if either is set both are, and voice needs the panel name.
std::optional<std::string> validate(const PanelConfig& c);

// True once MQTT and the panel name are set: the board runs the panel UI. A valid config that is not
// complete runs Wi-Fi only, serving the (password-protected) LAN settings page until it is finished.
bool config_complete(const PanelConfig& c);

// What a fresh OTA image must reach before it is confirmed (core/ota_guard.h holds it there for a minute):
// MQTT when it is configured, else Wi-Fi (a board that simply has no MQTT settings yet must not roll back);
// on a voice screen (voice configured) also the voice link.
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
