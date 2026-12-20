// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <Arduino.h>
#include <WebServer.h>

#include "core/panel_config.h"

// Settings web UI. In setup mode it runs a WPA2 SoftAP "nightstand-XXXX" (random
// per-boot passphrase shown on screen) with a
// captive DNS; in normal mode the same form is served at /config on the LAN.
// Saving a valid form stores it and reboots. Setup needs only Wi-Fi and the admin password;
// MQTT, panel name and voice can be finished later on the LAN page.
void portal_begin_setup();         // SoftAP + captive portal
void portal_begin_sta(const PanelConfig& current);  // /config on the station IP
void portal_loop();
bool portal_setup_active();
String portal_ap_ssid();
String portal_ap_pass();  // WPA2 passphrase of the setup AP, new every boot
WebServer& portal_server();

// Access control for the LAN pages: in normal mode every page needs HTTP digest
// auth (user "admin", the stored admin password); POSTs also need a same-origin
// Origin/Referer when one is sent. The SoftAP setup portal skips the digest auth.
// portal_guard sends the 401/403 itself; portal_request_allowed only checks (for
// upload callbacks, which cannot answer yet).
bool portal_guard(bool is_post);
bool portal_request_allowed(bool is_post);
