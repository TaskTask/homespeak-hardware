// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// LVGL pages drawn from PanelState. Taps become add-on events through `send`.
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/page_model.h"

using UiSend = void (*)(const std::string& ev);

void ui_init(PanelState* state, UiSend send);
// Call from the main loop. Rebuilds the page when the state changed. A change to the
// same page waits while a finger is down, so a drag is not cut off.
void ui_render(uint32_t now_ms);
// Same, but brings the page up to date even while a finger is down: for waking from the dark
// blank, where the waking touch is swallowed and no drag can be in progress.
void ui_render_now(uint32_t now_ms);
// The offline badge (top right) while the screen's link is down. banner: also dim the page under "Homespeak
// unreachable" (a screen with no MQTT to fall back to, once the link has been down a while).
void ui_set_offline(bool offline, bool banner = false);
// The boot screen (the startup page, shown until the add-on draws a page): the stages it is through.
struct BootStatus {
  std::string version, board, panel, wifi_ssid, ip;
  std::string id;          // the device ID, shown in the footer when there is no MQTT panel name
  bool homespeak = false;  // no MQTT: the server is Homespeak and the pages come from it (the "Pages" stage)
  bool wifi = false, mqtt = false;
  int voice = -1;  // -1 no voice server set, 0 link down, 1 up
};
void ui_set_boot_status(const BootStatus& status);
// The firmware's own screens outside the panel UI (ui/system_screens.cpp), drawn on the active screen: the setup
// portal (join this AP; its QR code), "finish setup" on the LAN (ip empty: still joining `ssid`), and a message.
void ui_show_setup_portal(const std::string& ssid, const std::string& pass, const std::string& version);
void ui_show_finish_setup(const std::string& ssid, const std::string& ip, const std::string& version);
void ui_show_message(const std::string& title, const std::string& detail);
// Pairing with Homespeak (docs/pairing.md). Looking for it (server empty) or connecting to it (server: its name or
// address); ip is the screen's address on the LAN for the settings page's Advanced section (empty while joining).
void ui_show_pair_search(const std::string& server, const std::string& ip, const std::string& version);
// The request is waiting for approval: the 6-digit code and the server's short certificate pin as shown
// ("577f ea77 3c74 f5fa", core/pairing.h short_pin_display), both to compare with Homespeak's Devices page, and the
// screen's device ID, which names the request there.
void ui_show_pair_code(const std::string& code, const std::string& pin, const std::string& server,
                       const std::string& device_id, const std::string& version);
// Something to read and one button (Try again, Pair again): a refused or expired request, a certificate that
// doesn't match. on_button runs on the tap (from lv_timer_handler).
void ui_show_pair_problem(const std::string& title, const std::string& detail, const std::string& button,
                          void (*on_button)(), const std::string& version);
// A doorbell camera frame (a baseline JPEG, core/doorbell.h) for the doorbell page: decoded and shown if
// that page is up. True when it was drawn (the panel then acks it, so the add-on sends the next).
bool ui_doorbell_frame(const uint8_t* jpeg, size_t len);
// A photo for the photo page (cardPhoto, ui/photo.cpp): decoded into its back buffer and shown with the page's
// transition. False when that page is not up, a transition is still running, or it would not decode.
bool ui_photo_frame(const uint8_t* jpeg, size_t len, uint32_t seq, uint32_t now_ms);
// The photo that is now on the panel, once: ack it (frameAck) so the server sends the next.
bool ui_photo_take_ack(uint32_t* seq);
// The photo page's backlight dip between photos: 255 none, down to 0 at the swap. Scales the backlight duty.
uint8_t ui_photo_dim(uint32_t now_ms);
// While a voice reply covers the screen the next photo waits (the board sets this each pass).
void ui_photo_hold(bool hold);
// For the touch filter (core/interaction.h PressFilter): whether the shown page has a title bar
// (and so the dead band under it), and when the shown screen first appeared (ms, lv_tick).
bool ui_header_shown();
uint32_t ui_screen_shown_ms();
// The touch test (POST /touch-test): corner targets and a dot with its x,y at each touch, over the page.
void ui_touch_test(bool on);
void ui_touch_test_mark(int x, int y);  // a press going down at x,y
bool ui_touch_test_on();
