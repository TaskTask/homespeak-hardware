#pragma once
#include <stdint.h>

// Backlight duty 0-255: 0 = off, 255 = full brightness, on either board.
//   Sunton 4.3": LEDC PWM on GPIO 2, 250 Hz, 8-bit. The driver needs a ~30 us on-pulse, so the
//                lowest duty steps are black.
//   Waveshare 7B: the IO expander's enable (EXIO2) and inverted PWM register; see core/backlight_map.h.
//                Call backlight_init() after Wire.begin() on the shared bus.
void backlight_init();
void backlight_set_duty(uint8_t duty);
uint8_t backlight_duty();
