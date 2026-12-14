// GT911 polling, ported from esp32-wireless-thermostat's gt911_read/poll_touch.
#include "board/touch_gt911.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

#include "board/display.h"
#if defined(NS_BOARD_WAVESHARE_7B)
#include "board/io_expander.h"
#endif

namespace {

#if defined(NS_BOARD_WAVESHARE_7B)
// Waveshare 7B: the GT911 shares the one I2C bus (GPIO 8 / 9, started in setup()) with the IO
// expander and the light sensor. Its reset is the expander's EXIO1, its INT is GPIO 4; holding INT
// low through reset selects address 0x5D (0x14 if INT is high). Sequence from Waveshare's
// gt911.cpp touch_gt911_init() and the GT911 datasheet.
constexpr int kTouchInt = 4;
uint8_t g_addr = 0x5D;
TwoWire& bus() { return Wire; }
#else
constexpr int kTouchI2cSda = 19;
constexpr int kTouchI2cScl = 20;
constexpr uint8_t g_addr = 0x5D;
TwoWire& bus() { return Wire1; }
#endif
bool g_ready = false;
uint16_t g_x_max = kDisplayWidth;
uint16_t g_y_max = kDisplayHeight;
uint8_t g_cfg[8] = {0};  // 0x8047..0x804E: version, x max, y max, touch number, module switch 1, 2
bool g_cfg_ok = false;

// The last press-down points (raw -> mapped), for checking the mapping against the screen.
struct DownPoint {
  uint16_t rx, ry;
  int16_t x, y;
  uint32_t ms;
};
constexpr int kDownLog = 8;
DownPoint g_down[kDownLog];
int g_down_n = 0;
bool g_was_down = false;
char g_debug[640];

bool gt911_read(uint16_t reg, uint8_t* buf, size_t len) {
  bus().beginTransmission(g_addr);
  bus().write(static_cast<uint8_t>((reg >> 8) & 0xFF));
  bus().write(static_cast<uint8_t>(reg & 0xFF));
  if (bus().endTransmission(false) != 0) return false;
  const size_t n = bus().requestFrom(static_cast<int>(g_addr), static_cast<int>(len));
  if (n != len) return false;
  for (size_t i = 0; i < len; ++i) buf[i] = bus().read();
  return true;
}

bool gt911_write(uint16_t reg, uint8_t val) {
  bus().beginTransmission(g_addr);
  bus().write(static_cast<uint8_t>((reg >> 8) & 0xFF));
  bus().write(static_cast<uint8_t>(reg & 0xFF));
  bus().write(val);
  return bus().endTransmission() == 0;
}

}  // namespace

#if defined(NS_BOARD_WAVESHARE_7B)
bool answers(uint8_t addr) {
  bus().beginTransmission(addr);
  return bus().endTransmission() == 0;
}

void reset_gt911() {
  pinMode(kTouchInt, OUTPUT);
  digitalWrite(kTouchInt, LOW);
  io_expander_set(exio::kTouchReset, false);
  delay(10);
  io_expander_set(exio::kTouchReset, true);  // INT low at the rising edge: address 0x5D
  delay(10);
  pinMode(kTouchInt, INPUT);  // polled over I2C; INT is not used after reset
  delay(60);                  // >= 50 ms before the first I2C access
  if (!answers(0x5D) && answers(0x14)) g_addr = 0x14;
  Serial.printf("[touch] GT911 reset, address 0x%02X\n", g_addr);
}
#endif

void touch_init() {
#if defined(NS_BOARD_WAVESHARE_7B)
  reset_gt911();
#else
  bus().begin(kTouchI2cSda, kTouchI2cScl, 400000U);
#endif
  uint8_t res[4] = {0};
  g_cfg_ok = gt911_read(0x8047, g_cfg, sizeof(g_cfg));
  if (g_cfg_ok) {
    Serial.printf("[touch] GT911 config v0x%02X switch1 0x%02X switch2 0x%02X\n", g_cfg[0], g_cfg[6], g_cfg[7]);
  }
  if (gt911_read(0x8048, res, 4)) {
    const uint16_t x_max = static_cast<uint16_t>(res[1] << 8 | res[0]);
    const uint16_t y_max = static_cast<uint16_t>(res[3] << 8 | res[2]);
    if (x_max > 0) g_x_max = x_max;
    if (y_max > 0) g_y_max = y_max;
    Serial.printf("[touch] GT911 resolution: %ux%u\n", g_x_max, g_y_max);
  } else {
    Serial.println("[touch] GT911 not responding");
  }
  g_ready = true;
}

bool touch_read(int16_t* x, int16_t* y) {
  if (!g_ready) return false;
  uint8_t status = 0;
  if (!gt911_read(0x814E, &status, 1)) return false;
  const uint8_t points = status & 0x0F;
  if ((status & 0x80) == 0 || points == 0) {
    gt911_write(0x814E, 0);
    if (status & 0x80) g_was_down = false;  // a report with no points: the finger lifted
    return false;
  }
  uint8_t data[8] = {0};
  if (!gt911_read(0x8150, data, sizeof(data))) return false;
  const uint16_t raw_x = static_cast<uint16_t>(data[1] << 8 | data[0]);
  const uint16_t raw_y = static_cast<uint16_t>(data[3] << 8 | data[2]);
  *x = (g_x_max != kDisplayWidth)
           ? static_cast<int16_t>(static_cast<uint32_t>(raw_x) * kDisplayWidth / g_x_max)
           : static_cast<int16_t>(raw_x);
  *y = (g_y_max != kDisplayHeight)
           ? static_cast<int16_t>(static_cast<uint32_t>(raw_y) * kDisplayHeight / g_y_max)
           : static_cast<int16_t>(raw_y);
  gt911_write(0x814E, 0);
  if (!g_was_down) {
    DownPoint& d = g_down[g_down_n % kDownLog];
    d = {raw_x, raw_y, *x, *y, millis()};
    ++g_down_n;
    Serial.printf("[touch] down raw %u,%u -> %d,%d\n", raw_x, raw_y, *x, *y);
  }
  g_was_down = true;
  return true;
}

const char* touch_debug_text() {
  int n = std::snprintf(g_debug, sizeof(g_debug),
                        "gt911 %s res %ux%u (display %dx%d) config v0x%02X switch1 0x%02X switch2 0x%02X\n",
                        g_ready ? "ready" : "absent", g_x_max, g_y_max, kDisplayWidth, kDisplayHeight, g_cfg[0],
                        g_cfg[6], g_cfg[7]);
  const int first = g_down_n > kDownLog ? g_down_n - kDownLog : 0;
  for (int i = g_down_n - 1; i >= first && n > 0 && n < static_cast<int>(sizeof(g_debug)); --i) {
    const DownPoint& d = g_down[i % kDownLog];
    n += std::snprintf(g_debug + n, sizeof(g_debug) - n, "down %lu ms ago raw %u,%u -> %d,%d\n",
                       static_cast<unsigned long>(millis() - d.ms), d.rx, d.ry, d.x, d.y);
  }
  return g_debug;
}
