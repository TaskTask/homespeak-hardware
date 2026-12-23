// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <optional>

struct BrightnessCfg {
  float dark_on_lux = 0.5f;   // below this the room is dark
  float dark_off_lux = 1.5f;  // above this it is lit again (hysteresis band)
  float dark_delay_s = 5.f;   // go dark only after this long below dark_on (a passing shadow is not night)
  uint8_t min_readable_pct = 8;
  float full_lux = 300.f;     // lux at which the curve reaches the ceiling
  float tau_s = 1.5f;         // smoothing time constant
  float first_lux_timeout_s = 5.f;  // give up waiting for a present sensor's first reading
};

// Lux -> backlight duty (0-255). The add-on's dimmode value for the current
// state is the ceiling; a dark room turns the backlight fully off.
//
// Power-on with a light sensor (await_first_lux()): the backlight stays OFF until the sensor's first reading, then
// goes to that reading's level: off in a dark room (straight away, without the dark delay), the readable floor in a
// dim one, else it eases up from the floor. A restart in a dark bedroom never lights the room, not even dimly
// (2026-12-22, Ryan: "boot dark in a dark room"). Only a tap (or a setup screen, awake_override) lights it before
// the reading, and then only to the readable floor. No reading within first_lux_timeout_s: the sensor counts as
// unavailable, and the panel goes to the readable floor, never higher (dim over bright).
//
// A sensor that was found at boot and stops reading later: the room's last state is kept while dark (a sensor that
// drops out at night doesn't light the room), else the readable floor (and under a lower ceiling, the ceiling).
//
// Without a sensor the backlight starts at start_duty() (the readable floor), never at the ceiling, and eases up to
// the add-on's level.
//
// Dark: the room counts as dark only once the light has stayed below dark_on_lux for dark_delay_s,
// so a shadow or a dip for a second or two does not black the screen out. Any reading at or above
// dark_on_lux restarts that wait. The first reading after await_first_lux() goes dark at once (a
// restart at night must not light the room for the delay). Waking is immediate: above dark_off_lux
// the room is lit again on that reading.
class Brightness {
 public:
  explicit Brightness(BrightnessCfg cfg = {});
  // A sensor is present but has not read yet: hold the backlight off until it does (or first_lux_timeout_s).
  void await_first_lux() {
    awaiting_lux_ = true;
    sensor_expected_ = true;
    waited_s_ = 0.f;
    duty_ = 0.f;
  }
  bool awaiting_lux() const { return awaiting_lux_; }
  uint8_t update(std::optional<float> lux, uint8_t addon_ceiling_pct, bool screensaver, bool awake_override,
                 float dt_s);
  bool is_dark() const { return dark_; }
  uint8_t readable_duty() const;
  // The duty to light the panel with at boot, before the first update(): 0 while a sensor's first reading is awaited.
  uint8_t start_duty() const { return awaiting_lux_ ? 0 : readable_duty(); }
  // A sensor was found: missing readings fall back dim (see above), not to the add-on's level.
  bool sensor_expected() const { return sensor_expected_; }
  const BrightnessCfg& cfg() const { return cfg_; }

 private:
  float target_pct(std::optional<float> lux, uint8_t ceiling_pct, bool awake) const;
  BrightnessCfg cfg_;
  bool dark_ = false;
  bool awaiting_lux_ = false;
  bool sensor_expected_ = false;
  float waited_s_ = 0.f;
  float below_s_ = 0.f;  // how long the light has been below dark_on, while not yet dark
  float duty_;
};
