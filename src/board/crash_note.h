// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <string>

// What the task watchdog saw. The watchdog here watches core 0's idle task only (CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0),
// so a task_wdt reset means something on core 0 ran 5 s without blocking. Its interrupt handler, just before the
// panic, notes which task was running on each core in RTC memory, which a panic reset keeps; the next boot reads it.
// Without a serial capture this is the only trace of the culprit.
//
// "cpu0 <task>, cpu1 <task>" after a task watchdog reset, else empty. Read once at boot, then cleared.
const std::string& crash_note();
