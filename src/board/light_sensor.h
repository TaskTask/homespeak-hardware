// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <optional>

// The VEML7700 (address 0x10) on the sensor bus, read about once a second: Wire, SDA 18 / SCL 17 on the
// Sunton; SDA 8 / SCL 9 on the Waveshare 7B (I2C header H1, shared with touch and the expander).
// Call light_sensor_begin after Wire.begin, and only when the boot scan found the sensor.
void light_sensor_begin();
// Polls the sensor; never waits on it. True when a new reading came in.
bool light_sensor_loop(uint32_t now_ms);
// Latest lux, or empty when there is no sensor or it has stopped answering.
std::optional<float> light_sensor_lux();
