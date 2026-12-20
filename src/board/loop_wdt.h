// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

// The task watchdog over loop() and both cores' idle tasks.
//
// Why: ESP-IDF's default watches only core 0's idle task, so a loop() stuck on core 1 (or a core 1 that never
// idles) hung the screen with no reset at all. With this, a hang resets the board: a confirmed image starts again,
// and an image still on trial is rolled back by the bootloader (docs/ota-rollback.md).
//
// The timeout is longer than the IDF's 5 s because loop() legitimately blocks for a while in some HTTP handlers:
// a firmware upload is one handleClient() call of several minutes, fed per chunk, and its chunks may be up to
// kUploadReadTimeoutMs (30 s, board/ota.cpp) apart; the screenshot is fed per row. setup() is covered too: it must
// finish within the timeout.
#include <cstdint>

constexpr uint32_t kLoopWdtTimeoutMs = 60000;

// Call first thing in setup(), from the loop task: subscribes it and watches both idle tasks.
void loop_wdt_begin();

// Feed from inside a long blocking step on the loop task. A no-op if loop_wdt_begin() wasn't called or failed.
void loop_wdt_feed();
