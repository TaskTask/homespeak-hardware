// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Raw diagnostics when the mount fails: is anything on these pins at all? Read-only: only CMD0 (go idle) and
// CMD8 (interface condition), which change nothing on a card.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <driver/gpio.h>

// Each pin's level with the internal pull-down, then the pull-up: "high/high" means an external pull-up
// (the board wires something there), "low/high" means the pin floats (nothing, or no pull-up fitted).
static void pin_levels(const int* pins, int n) {
  for (int i = 0; i < n; ++i) {
    pinMode(pins[i], INPUT_PULLDOWN); delay(5); int lo = digitalRead(pins[i]);
    pinMode(pins[i], INPUT_PULLUP); delay(5); int hi = digitalRead(pins[i]);
    pinMode(pins[i], INPUT);
    Serial.printf("[sd]   GPIO %d: pull-down reads %d, pull-up reads %d%s\n", pins[i], lo, hi,
                  (lo && hi) ? " (held high externally)" : (!lo && !hi) ? " (held low externally)" : " (floating)");
  }
}

static uint8_t cmd(SPIClass& spi, uint8_t c, uint32_t arg, uint8_t crc, uint8_t* extra, int nextra) {
  spi.transfer(0x40 | c);
  spi.transfer(arg >> 24); spi.transfer(arg >> 16); spi.transfer(arg >> 8); spi.transfer(arg);
  spi.transfer(crc);
  uint8_t r = 0xFF;
  for (int i = 0; i < 10 && (r = spi.transfer(0xFF)) == 0xFF; ++i) {}
  for (int i = 0; i < nextra; ++i) extra[i] = spi.transfer(0xFF);
  return r;
}

// CMD0 then CMD8 at 400 kHz. A card answers CMD0 with 0x01; 0xFF means MISO never moved (no card, or not that
// pin); 0x00 means MISO stuck low.
static void raw_cmd0(int cs, int mosi, int sck, int miso) {
  // The pull-up through the IDF, after spi.begin: Arduino's pinMode on a pin the bus owns detaches it from the
  // bus (MISO then reads 0, which the first version of this probe did).
  SPIClass spi(FSPI);
  spi.begin(sck, miso, mosi, -1);
  gpio_pullup_en(static_cast<gpio_num_t>(miso));
  pinMode(cs, OUTPUT); digitalWrite(cs, HIGH);
  spi.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  for (int i = 0; i < 10; ++i) spi.transfer(0xFF);  // 80 clocks with CS high
  uint8_t r0[3] = {0}, r8[4] = {0}, r0b = 0;
  digitalWrite(cs, LOW);
  uint8_t a = cmd(spi, 0, 0, 0x95, nullptr, 0);
  digitalWrite(cs, HIGH); spi.transfer(0xFF);
  digitalWrite(cs, LOW);
  r0b = cmd(spi, 0, 0, 0x95, nullptr, 0);
  uint8_t b = cmd(spi, 8, 0x1AA, 0x87, r8, 4);
  digitalWrite(cs, HIGH); spi.transfer(0xFF);
  spi.endTransaction();
  spi.end();
  (void)r0;
  Serial.printf("[sd]   raw CS %d MOSI %d SCK %d MISO %d: CMD0 0x%02X, again 0x%02X, CMD8 0x%02X [%02X %02X %02X %02X]%s\n",
                cs, mosi, sck, miso, a, r0b, b, r8[0], r8[1], r8[2], r8[3],
                (a == 0x01 || r0b == 0x01) ? "  <- a card answered" : (a == 0xFF && r0b == 0xFF) ? "  (no answer)" : "");
}
