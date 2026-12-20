// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/light_sensor.h"

#include <Arduino.h>
#include <Wire.h>

#include "core/veml7700.h"

namespace {

class WireBus : public Veml7700Bus {
 public:
  bool write16(uint8_t reg, uint16_t value) override {
    Wire.beginTransmission(veml7700::kAddr);
    Wire.write(reg);
    Wire.write(static_cast<uint8_t>(value & 0xFF));
    Wire.write(static_cast<uint8_t>(value >> 8));
    return Wire.endTransmission() == 0;
  }
  bool read16(uint8_t reg, uint16_t* value) override {
    Wire.beginTransmission(veml7700::kAddr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(veml7700::kAddr, static_cast<uint8_t>(2)) != 2) return false;
    const uint8_t lo = Wire.read();
    const uint8_t hi = Wire.read();
    *value = static_cast<uint16_t>(lo | (hi << 8));
    return true;
  }
};

WireBus g_bus;
Veml7700 g_sensor(g_bus);
bool g_was_valid = false;
int g_last_range = -1;

}  // namespace

void light_sensor_begin() { g_sensor.begin(millis()); }

bool light_sensor_loop(uint32_t now_ms) {
  if (!g_sensor.started()) return false;
  const bool fresh = g_sensor.poll(now_ms);
  const bool valid = g_sensor.lux().has_value();
  if (valid != g_was_valid) {
    g_was_valid = valid;
    Serial.printf("[lux] VEML7700 %s\n", valid ? "reading" : "not answering; backlight follows the add-on dimmode");
  }
  if (fresh && g_sensor.range() != g_last_range) {
    g_last_range = g_sensor.range();
    const veml7700::Range& r = veml7700::kRanges[g_last_range];
    Serial.printf("[lux] %.3f lx (%u counts), range %d: %u ms\n", *g_sensor.lux(), g_sensor.counts(), g_last_range,
                  r.it_ms);
  }
  return fresh;
}

std::optional<float> light_sensor_lux() { return g_sensor.lux(); }
