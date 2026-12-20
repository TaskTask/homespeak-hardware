// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Follows MQTT packet boundaries in the bytes read from the broker. PubSubClient's readPacket() gives up when a
// byte takes longer than the socket timeout and leaves the rest of that packet in the stream; its next read then
// takes payload bytes (a doorbell JPEG) for packet headers and every later message, PINGRESP included, is lost
// until the keepalive gives up a minute later (voice_dev, RSSI -78, 2026-12-14). mid_packet() after a loop()
// tells the net task that happened, so it can drop the connection and reconnect at once.
class MqttFramer {
 public:
  void reset();
  void feed(uint8_t b);
  bool mid_packet() const { return state_ != State::kHeader; }

 private:
  enum class State : uint8_t { kHeader, kLength, kBody };
  State state_ = State::kHeader;
  uint32_t remaining_ = 0;
  uint32_t multiplier_ = 1;
  uint8_t length_bytes_ = 0;
};
