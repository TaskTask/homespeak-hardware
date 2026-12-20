// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

#include <string>

// Restarts the firmware makes on purpose (after an upload, a settings save or wipe, a rollback, the net watchdog).
//
// Why one path: esp_restart() run while core 0 is still busy with Wi-Fi, lwIP or the voice link's TLS (their buffers
// are in PSRAM) sometimes stalled, and the RTC watchdog finished the restart a second later: rst:0x10
// RTCWDT_RTC_RST, reported as reset "wdt" (docs/ota-rollback.md, "Restarts that read reset wdt"; voice_dev after
// uploads, 2026-12-14 and again 2026-12-15 with f8d0fe4). system_restart() closes the voice link, logs each step
// (time, core, task) to the serial port, and calls esp_restart() from core 0; it leaves `why` in NVS so the next boot
// reports the restart as what it was.
[[noreturn]] void system_restart(const char* why);

// At boot, before Wi-Fi starts: registers the shutdown handler that logs the last step of a restart.
void system_restart_init();

// At boot: the reason the previous image left before its deliberate restart ("ota", "settings", ...), or empty.
// Cleared as it is read, so it names one restart only.
std::string restart_note_take();
