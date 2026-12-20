// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <WebServer.h>

// Web firmware upload at /update (from esp32-wireless-thermostat's ota_web_updater),
// plus /screenshot (BMP of the last frame). The server is serviced from the main
// loop, so Update.write runs on the loop task's internal-RAM stack.
void ota_web_setup(WebServer& server);
bool ota_in_progress();
// Why the board last restarted, as the boot report has it: a deliberate restart's own name ("ota", "settings", ...,
// board/restart.h) or the hardware's reason (ota_reset_reason_name). Valid after ota_rollback_begin().
const char* ota_boot_reset();
// The hardware's reason when a deliberate restart did not end as a plain software reset ("wdt": rst:0x10, it
// stalled), else "". Valid after ota_rollback_begin().
const char* ota_boot_reset_hw();
// Uploads need the admin digest auth, are refused while the running image is still unconfirmed, and are refused
// when the image's board marker names another board (core/ota_guard.h). GET /info (no auth) returns the boot
// report.
//
// Rollback guard: a fresh image (first boot after OTA, ESP-IDF pending-verify) is marked valid once it has been
// healthy for 60 s without a break (MQTT connected, plus the voice link on a voice screen; Wi-Fi when MQTT is not
// configured yet, see ota_image_healthy). A reset before that boots the previous image (the bootloader does it);
// no confirmation within 5 minutes rolls back from a timer, even if loop() is stuck.
// ota_rollback_begin() also publishes the boot report, retained on tele/<panel>/boot.
void ota_rollback_begin();
void ota_rollback_check(bool healthy);
// Why the board last restarted: poweron, software, panic, task_wdt, int_wdt, brownout, ...
const char* ota_reset_reason_name();
