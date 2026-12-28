// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <string>
#include <string_view>

#include "core/panel_config.h"

// Wi-Fi + MQTT + SNTP on its own task, so the UI loop never waits on the network.
// With no MQTT host configured it only keeps Wi-Fi up (and SNTP).
// net_loop() (main task) delivers received CustomSend payloads to on_payload.
void net_begin(const PanelConfig& cfg, void (*on_payload)(std::string_view));
void net_loop();
// The newest doorbell camera frame from cmnd/<panel>/Image (core/doorbell.h), if one came since the last call.
bool net_take_frame(std::string* out);
bool net_mqtt_connected();
bool net_wifi_connected();
// The Wi-Fi signal now, in dBm (0 while not joined).
int net_rssi();
// Increments every time a new MQTT session comes up.
uint32_t net_session();
void net_publish_event(const std::string& ev);  // wraps as {"CustomRecv":...}
// Call before net_begin. Without a light sensor no lux entity is announced to HA
// and net_publish_lux is ignored.
void net_set_lux_sensor_present(bool present);
void net_publish_lux(float lux);
// The backlight duty actually applied (0-255); call every pass. Published as a % sensor, debounced.
void net_report_backlight(uint8_t duty);
// The boot report (core/ota_guard.h), retained on tele/<panel>/boot: published once MQTT is up, again on every new
// session and whenever it changes. HA gets diagnostic sensors Firmware, Last restart and Firmware update from it.
void net_set_boot_report(const std::string& json);
std::string net_ip();
