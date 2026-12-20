// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/mqtt_framer.h"

void MqttFramer::reset() {
  state_ = State::kHeader;
  remaining_ = 0;
  multiplier_ = 1;
  length_bytes_ = 0;
}

void MqttFramer::feed(uint8_t b) {
  switch (state_) {
    case State::kHeader:
      state_ = State::kLength;
      remaining_ = 0;
      multiplier_ = 1;
      length_bytes_ = 0;
      return;
    case State::kLength:
      remaining_ += (b & 0x7f) * multiplier_;
      multiplier_ <<= 7;
      ++length_bytes_;
      if (b & 0x80) {
        // A remaining length has at most 4 bytes; past that the stream is garbage, so stay mid-packet.
        if (length_bytes_ >= 4) {
          state_ = State::kBody;
          remaining_ = UINT32_MAX;
        }
        return;
      }
      state_ = remaining_ == 0 ? State::kHeader : State::kBody;
      return;
    case State::kBody:
      if (--remaining_ == 0) state_ = State::kHeader;
      return;
  }
}
