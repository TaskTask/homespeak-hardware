// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/io_expander.h"

#if defined(NS_BOARD_WAVESHARE_7B)
#include <Arduino.h>
#include <Wire.h>

namespace {

uint8_t g_out = 0xFF;
bool g_present = false;

bool write_reg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(exio::kAddr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

}  // namespace

bool io_expander_begin() {
  g_out = static_cast<uint8_t>(0xFF & ~(1u << exio::kBacklightEn) & ~(1u << exio::kUsbCanSel));
  g_present = write_reg(exio::kRegMode, 0xFF) && write_reg(exio::kRegOutput, g_out);
  Serial.printf("[exio] IO expander 0x%02X %s\n", exio::kAddr, g_present ? "ready" : "NOT ANSWERING (no backlight, panel power or touch reset)");
  return g_present;
}

bool io_expander_present() { return g_present; }

bool io_expander_set(uint8_t pin, bool high) {
  const uint8_t next = high ? static_cast<uint8_t>(g_out | (1u << pin)) : static_cast<uint8_t>(g_out & ~(1u << pin));
  g_out = next;
  return write_reg(exio::kRegOutput, g_out);
}

bool io_expander_pwm(uint8_t value) { return write_reg(exio::kRegPwm, value); }
#endif
