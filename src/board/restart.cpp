// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/restart.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_rom_sys.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "board/backlight.h"
#include "board/voice_link.h"

namespace {
constexpr const char* kNs = "sys";
constexpr const char* kKey = "restart";

// One line per step, with the time, the core and the task, flushed before the next step: a capture of a restart that
// ends in rst:0x10 shows how far it got. esp_restart() itself is silent past the shutdown handlers, so
// restart_shutdown_marker (registered at boot, so it runs after Wi-Fi's own handler) prints the last line we can.
void step(const char* what) {
  Serial.printf("[sys] restart %lu ms core %d task %s: %s\n", static_cast<unsigned long>(millis()), xPortGetCoreID(),
                pcTaskGetName(nullptr), what);
  Serial.flush();
}

void restart_shutdown_marker() { esp_rom_printf("[sys] restart: shutdown handlers done, core %d\n", xPortGetCoreID()); }

void restart_task(void*) {
  step("esp_restart");
  esp_restart();
}
}  // namespace

void system_restart_init() { esp_register_shutdown_handler(restart_shutdown_marker); }

void system_restart(const char* why) {
  Serial.printf("[sys] restarting (%s)\n", why);
  step("note");
  Preferences nvs;
  if (nvs.begin(kNs, false)) {
    nvs.putString(kKey, why);
    nvs.end();
  }
  // The backlight off first: the panel stops being driven as the chip resets, and on the 7B the IO expander would
  // keep the backlight lit through the reset over whatever the panel shows then. The next boot lights it again
  // from the light sensor (core/brightness.h).
  step("backlight off");
  backlight_set_duty(0);
  step("voice link");
  voice_stop_for_restart();
  // Wi-Fi is left to esp_restart()'s own shutdown handler (esp_wifi_stop). 6334f16 turned it fully off here
  // (WiFi.mode(WIFI_OFF): stop, deinit, PHY and modem clock off) and every restart that took this path stalled
  // into rst:0x10 on voice_dev, against none of the plain esp_restart() ones that day.
  //
  // The last step runs on core 0 at top priority, so esp_restart_noos() takes its PRO CPU branch: core 1 is reset
  // and stalled, then both cores reset together, instead of resetting and unstalling core 0 from core 1. The caller
  // (the loop task, on core 1) waits here.
  if (xPortGetCoreID() != 0 &&
      xTaskCreatePinnedToCore(restart_task, "restart", 4096, nullptr, configMAX_PRIORITIES - 1, nullptr, 0) == pdPASS) {
    for (;;) vTaskDelay(portMAX_DELAY);
  }
  restart_task(nullptr);
  for (;;) {
  }
}

std::string restart_note_take() {
  Preferences nvs;
  if (!nvs.begin(kNs, false)) return {};
  std::string why;
  if (nvs.isKey(kKey)) {
    why = nvs.getString(kKey).c_str();
    nvs.remove(kKey);
  }
  nvs.end();
  return why;
}
