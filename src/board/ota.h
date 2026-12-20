// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <WebServer.h>

#include <string>
#include <string_view>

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

// Updates from Homespeak (TaskTask/homespeak docs/plans/firmware-updates.md), offered on the voice link: fw.offer
// carries the release's signed manifest; the screen checks it (core/fw_offer.h), downloads the image from Homespeak
// over the link's own pinned https, and writes it like an upload: board marker and sha256 checked before
// Update.end(), then the same rollback guard. The download runs on its own task (PSRAM stack, TLS); the chunks come
// back to the loop task, which does the flash writes (a task with its stack in PSRAM must never write flash).
// Refused while the running image is unconfirmed, during an upload, or while `busy` (a voice turn, the doorbell).
// Main task: a fw.* message from the link; true when it was one.
bool ota_pull_message(std::string_view m, bool busy);
// Main task, every loop: writes what has been downloaded, sends progress and the result, restarts when done. `busy`
// cancels a download under way (a voice turn started, the doorbell rang).
void ota_pull_loop(bool busy);
// The fw.state message: what runs, whether it is on trial, what a rollback came back from. Sent when the link
// comes up and when the image is confirmed.
std::string ota_fw_state();
