// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/crash_note.h"

#include <esp_attr.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t kMagic = 0x57445431;  // "WDT1"

struct Note {
  uint32_t magic;
  char cpu[2][configMAX_TASK_NAME_LEN];
};

RTC_NOINIT_ATTR Note g_note;

}  // namespace

// Called by ESP-IDF's task watchdog interrupt before it panics (esp_task_wdt.h). Interrupt context: no logging,
// no allocation.
extern "C" void esp_task_wdt_isr_user_handler(void) {
  for (int core = 0; core < 2; ++core) {
    TaskHandle_t t = xTaskGetCurrentTaskHandleForCore(core);
    const char* name = t != nullptr ? pcTaskGetName(t) : "?";
    std::strncpy(g_note.cpu[core], name != nullptr ? name : "?", sizeof(g_note.cpu[core]) - 1);
    g_note.cpu[core][sizeof(g_note.cpu[core]) - 1] = '\0';
  }
  g_note.magic = kMagic;
}

const std::string& crash_note() {
  static bool read = false;
  static std::string note;
  if (!read) {
    read = true;
    if (g_note.magic == kMagic) {
      char buf[64];
      std::snprintf(buf, sizeof(buf), "cpu0 %s, cpu1 %s", g_note.cpu[0], g_note.cpu[1]);
      note = buf;
    }
    g_note.magic = 0;
  }
  return note;
}
