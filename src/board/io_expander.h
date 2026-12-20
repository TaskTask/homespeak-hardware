// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Waveshare ESP32-S3-Touch-LCD-7B only: the board's "IO EXTENSION" chip at I2C 0x24 (on the
// shared bus, GPIO 8 SDA / 9 SCL). It drives the pins the RGB panel leaves no GPIOs for:
// touch reset, backlight enable, LCD power, SD chip select, USB/CAN select, plus one 8-bit PWM
// output that sets the backlight level.
//
// Register map and pin roles from Waveshare's demo driver io_extension.{h,cpp}
// (github.com/waveshareteam/ESP32-S3-Touch-LCD-7B, examples/Arduino/examples/*/io_extension.*)
// and the wiki pin tables (waveshare.com/wiki/ESP32-S3-Touch-LCD-7B, "IO EXTENSION" columns).
// Every write is a two-byte I2C write: [register, value].
#if defined(NS_BOARD_WAVESHARE_7B)
#include <stdint.h>

namespace exio {
constexpr uint8_t kAddr = 0x24;
constexpr uint8_t kRegMode = 0x02;    // one bit per pin, 1 = output
constexpr uint8_t kRegOutput = 0x03;  // one bit per pin, the output level
constexpr uint8_t kRegInput = 0x04;
constexpr uint8_t kRegPwm = 0x05;     // backlight level, 0 = brightest (see board/backlight.cpp)
constexpr uint8_t kRegAdc = 0x06;     // battery voltage divider (unused)

constexpr uint8_t kTouchReset = 1;  // EXIO1 TP_RST, active low
constexpr uint8_t kBacklightEn = 2; // EXIO2 DISP: the backlight boost converter's enable
constexpr uint8_t kLcdReset = 3;    // EXIO3, kept high
constexpr uint8_t kSdCs = 4;        // EXIO4 SD_CS, the card's DAT3: kept high, so the card answers in SD mode
                                    // (board/sd_card.cpp, 1-bit SDMMC)
constexpr uint8_t kUsbCanSel = 5;   // EXIO5: low = USB on GPIO 19/20, high = CAN. Kept low: CAN is unused, and the
                                    // "USB" port is the board's USB link (flashing, USB-JTAG console)
constexpr uint8_t kLcdVddEn = 6;    // EXIO6 LCD_VDD_EN: panel power, must be high
}  // namespace exio

// Sets every pin to output and writes the initial levels: everything high (as Waveshare's demos
// leave them) except the backlight enable, which starts off, and the USB/CAN select, which stays on
// USB. Waveshare's demos drive it high (CAN), which drops the "USB" port's link the moment the
// firmware boots; on the first 7B the "UART1" port did not reach the ESP32 (2026-12-18), so the
// "USB" port was its only way in. Wire must already be started.
// False if the chip did not answer.
bool io_expander_begin();
bool io_expander_present();
bool io_expander_set(uint8_t pin, bool high);
bool io_expander_pwm(uint8_t value);
#endif
