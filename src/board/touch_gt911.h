// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

// GT911 capacitive touch, address 0x5D: Sunton on its own bus (Wire1, SDA 19 / SCL 20); Waveshare 7B
// on the shared bus (Wire, SDA 8 / SCL 9), reset through the IO expander; CrowPanel 7.0 on the shared
// header bus (Wire, SDA 19 / SCL 20), reset through its PCA9557 (v3.0) or GPIO 38, 0x5D or 0x14.
void touch_init();
// Returns true while a finger is down; x/y are display coordinates.
bool touch_read(int16_t* x, int16_t* y);
// For the bench: the GT911's reported resolution and switch bytes, and the last few press-down
// points as raw controller coordinates and the display coordinates they mapped to (plain text).
const char* touch_debug_text();
