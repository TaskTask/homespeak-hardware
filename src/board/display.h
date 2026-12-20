// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <lvgl.h>

#include "core/screen.h"  // kDisplayWidth, kDisplayHeight for the board being built

// Initialise the RGB panel and register it with LVGL (call lv_init() first is not
// needed; display_init() does it). Returns false if the panel could not be created,
// in which case the firmware keeps running headless.
bool display_init();
lv_display_t* display_get();

// Copy of the last completed frame (RGB565), or nullptr before the first flush.
const uint16_t* display_front_buffer();
