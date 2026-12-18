// XVF3800 control over I2C (the Seeed reSpeaker Flex's I2S images, address 0x2C).
//
// The framing is the XMOS device-control protocol, as formatBCE's respeaker_xvf3800 ESPHome component and Seeed's
// xvf_host.py use it:
//   write: [resid, cmdid, n, payload x n]
//   read:  write [resid, cmdid | 0x80, n + 1], then read n + 1 bytes: a status byte, then the payload.
// Status 0 is done. 1 (CTRL_WAIT) and 64 (SERVICER_COMMAND_RETRY) mean "busy, ask again"; anything else is an error.
// Nothing here saves to the chip's flash: a write lasts until the XVF3800 reboots or loses power.
#pragma once

#include <Arduino.h>
#include <Wire.h>

namespace xvf {

constexpr uint8_t kAddr = 0x2C;
constexpr uint8_t kReadBit = 0x80;
constexpr uint8_t kDone = 0;
constexpr uint8_t kWait = 1;
constexpr uint8_t kRetry = 64;

// Returns 0 and fills `out` (len bytes) on success; the XVF3800's status byte, or 0x100 + the Wire error, otherwise.
inline int read(uint8_t resid, uint8_t cmd, uint8_t len, uint8_t *out) {
  int last = 0x1FF;
  for (int attempt = 0; attempt < 20; ++attempt) {
    Wire.beginTransmission(kAddr);
    Wire.write(resid);
    Wire.write(uint8_t(cmd | kReadBit));
    Wire.write(uint8_t(len + 1));
    uint8_t err = Wire.endTransmission(true);
    if (err != 0) {
      last = 0x100 + err;
      delay(5);
      continue;
    }
    size_t got = Wire.requestFrom(int(kAddr), int(len + 1));
    if (got != size_t(len + 1)) {
      last = 0x1FE;
      delay(5);
      continue;
    }
    uint8_t status = Wire.read();
    for (int i = 0; i < len; ++i) out[i] = Wire.read();
    if (status == kDone) return 0;
    last = status;
    if (status != kWait && status != kRetry) return status;
    delay(5);
  }
  return last;
}

// Returns 0 on success, 0x100 + the Wire error otherwise.
inline int write(uint8_t resid, uint8_t cmd, const uint8_t *payload, uint8_t len) {
  Wire.beginTransmission(kAddr);
  Wire.write(resid);
  Wire.write(cmd);
  Wire.write(len);
  for (int i = 0; i < len; ++i) Wire.write(payload[i]);
  uint8_t err = Wire.endTransmission(true);
  return err == 0 ? 0 : 0x100 + err;
}

}  // namespace xvf
