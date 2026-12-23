// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

// Backlight duty 0-255: 0 = off, 255 = full brightness, on either board.
//   Sunton 4.3": LEDC PWM on GPIO 2, 250 Hz, 8-bit. The driver needs a ~30 us on-pulse, so the
//                lowest duty steps are black.
//   Waveshare 7B: the IO expander's enable (EXIO2) and inverted PWM register; see core/backlight_map.h.
//                Call backlight_init() after Wire.begin() on the shared bus.
//   CrowPanel 7.0: GPIO 2 on/off only (duty > 0 is full); backlight_duty() then reads 255 or 0.
// The backlight dims (PWM): false on the CrowPanel 7.0, whose backlight is on or off. Said in the protocol 2 hello
// (`backlight-pwm`), so Homespeak knows brightness levels mean on or off there.
#if defined(NS_BOARD_CROWPANEL_7) && !defined(NS_CROWPANEL_BL_PWM)
inline constexpr bool kBacklightDims = false;
#else
inline constexpr bool kBacklightDims = true;
#endif
void backlight_init();
void backlight_set_duty(uint8_t duty);
uint8_t backlight_duty();
