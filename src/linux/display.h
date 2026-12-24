// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The Pi's panel and its touch (docs/linux.md). The page is drawn by LVGL into one full-frame RGB565 buffer in RAM;
// each finished frame is copied to the back of two KMS dumb buffers and page-flipped onto the HDMI output, so there is
// no tearing, no X and no compositor. The display is always on: nothing here ever blanks it (no backlight, no DPMS).
// Headless (--headless) draws the same frames into RAM only, for running beside the old frame during staging and for
// tests; the control socket's screenshot reads them either way.
#include <lvgl.h>

#include <cstdint>
#include <string>

#include "core/screen.h"

// Creates the LVGL display. drm: take the KMS output (the first connected connector on /dev/dri/card*, or `device`);
// false if it can't (X still holds it, no output connected), and the caller may fall back to headless.
bool display_open(bool drm, const std::string& device = "");
bool display_headless();
std::string display_describe();  // "card1 HDMI-A-1 1024x600@60" or "headless"
// The last frame drawn (kDisplayWidth x kDisplayHeight RGB565).
const uint16_t* display_frame();

// Touch: the first input device with absolute X/Y and a touch button (the panel's USB HID, e.g. QDtech MPI7003), or
// `device`; scaled from its own range to the panel's pixels. Reopened if it goes away.
void touch_open(const std::string& device = "");
// The current state, after reading every event that has come in. False when not touched.
bool touch_read(int16_t* x, int16_t* y);
std::string touch_describe();
