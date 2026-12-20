// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Waveshare ESP32-S3-Touch-LCD-7B backlight (pure maths, so it is unit tested on both builds).
//
// The 7B lights the panel with an AP3032 boost converter (schematic "Backlight", U3). It is
// switched by DISP (IO expander EXIO2 -> the AP3032's EN) and dimmed by the expander's PWM output
// (EXIO_PWM), RC-filtered into the converter's FB pin: the higher the PWM value, the more current
// is injected into FB and the dimmer the LEDs. So the expander's 8-bit PWM register (0x05) is
// inverted: 0 is brightest, and Waveshare's demo driver caps it at 97% (247) "to prevent the screen
// from completely turning off" (io_extension.cpp, IO_EXTENSION_Pwm_Output). Their slider demo
// (15_LVGL_SLIDER) maps slider 100 -> register 0 (full) and slider 0 -> 247 (dimmest).
//
// The firmware's backlight duty (core/brightness.h) is 0-255 with 0 = off and 255 = full, as on the
// 4.3" board's LEDC PWM. Duty 0 turns the converter off (EXIO2 low); 1..255 map linearly onto the
// register's 247..0, so the light-sensor curve, the readable floor and the dark-room off work
// unchanged. The analog (FB) dimming has no PWM flicker or whine.
namespace backlight7b {
constexpr uint8_t kPwmBrightest = 0;
constexpr uint8_t kPwmDimmest = 247;  // Waveshare's cap; above it the panel may go fully dark

constexpr bool enabled_for_duty(uint8_t duty) { return duty > 0; }

constexpr uint8_t pwm_for_duty(uint8_t duty) {
  if (duty == 0) return kPwmDimmest;  // enable is off anyway
  // duty 255 -> 0, duty 1 -> 246 (rounded)
  return static_cast<uint8_t>((static_cast<uint32_t>(kPwmDimmest) * (255u - duty) + 127u) / 255u);
}
}  // namespace backlight7b
