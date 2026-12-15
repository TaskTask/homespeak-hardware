#pragma once

#include <string>

// Restarts the firmware makes on purpose (after an upload, a settings save or wipe, a rollback, the net watchdog).
//
// Why one path: esp_restart() run while core 0 is still busy with Wi-Fi, lwIP or the voice link's TLS (their buffers
// are in PSRAM) sometimes stalled, and the RTC watchdog finished the restart a second later: rst:0x10
// RTCWDT_RTC_RST, reported as reset "wdt" (docs/ota-rollback.md, "Restarts that read reset wdt"; voice_dev after
// uploads, 2026-12-14 and again 2026-12-15 with f8d0fe4). system_restart() closes the voice link, stops Wi-Fi and lets
// core 0 settle before esp_restart(), and leaves `why` in NVS so the next boot reports the restart as what it was.
[[noreturn]] void system_restart(const char* why);

// At boot: the reason the previous image left before its deliberate restart ("ota", "settings", ...), or empty.
// Cleared as it is read, so it names one restart only.
std::string restart_note_take();
