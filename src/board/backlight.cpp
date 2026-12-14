// Ported from esp32-wireless-thermostat's init_backlight/apply_backlight (Sunton);
// the Waveshare 7B path is described in core/backlight_map.h.
#include "board/backlight.h"

#include <Arduino.h>

#if defined(NS_BOARD_WAVESHARE_7B)
#include "board/io_expander.h"
#include "core/backlight_map.h"

namespace {
uint8_t g_duty = 0;
bool g_written = false;  // nothing sent yet: the first set always writes
}  // namespace

void backlight_init() {
  io_expander_begin();  // also powers the panel (LCD_VDD_EN) and leaves the backlight off
  g_written = false;
  backlight_set_duty(0);
}

void backlight_set_duty(uint8_t duty) {
  // Called every 20 ms with the eased level: only talk to the expander when it changes.
  if (g_written && duty == g_duty) return;
  const bool was_on = g_written && backlight7b::enabled_for_duty(g_duty);
  g_duty = duty;
  g_written = true;
  bool ok = true;
  if (backlight7b::enabled_for_duty(duty)) {
    ok = io_expander_pwm(backlight7b::pwm_for_duty(duty));  // level first, so it never flashes full
    if (ok && !was_on) ok = io_expander_set(exio::kBacklightEn, true);
  } else {
    ok = io_expander_set(exio::kBacklightEn, false);
    io_expander_pwm(backlight7b::kPwmDimmest);
  }
  if (!ok) g_written = false;  // a missed write is retried on the next call
}

uint8_t backlight_duty() { return g_duty; }

#else

namespace {
constexpr int kBacklightPin = 2;
// The backlight driver needs ~30 us per enable pulse to start, so ultrasonic
// PWM can't dim. 250 Hz sits where the ear is far less sensitive to whine.
constexpr int kBacklightFreq = 250;
constexpr int kBacklightResolution = 8;
uint8_t g_duty = 0;
}  // namespace

void backlight_init() {
  ledcAttach(kBacklightPin, kBacklightFreq, kBacklightResolution);
  backlight_set_duty(0);
}

void backlight_set_duty(uint8_t duty) {
  g_duty = duty;
  ledcWrite(kBacklightPin, duty);
}

uint8_t backlight_duty() { return g_duty; }

#endif
