// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The doorbell page's camera frames. The add-on fetches the doorbell camera from Home Assistant (the screen
// never holds a Home Assistant token), scales each frame to fit the panel and sends it as a baseline JPEG on
// cmnd/<panel>/Image (core/panel_config.h image_topic), one at a time:
//
//   <seq>\n<JPEG bytes>      seq: decimal, counts up from 1 for each doorbell ring
//
// The panel answers each frame it drew with event,frameAck,<seq> (core/protocol.h ev_frame_ack) and the
// add-on sends the next only then (or after a second without an ack), so frames never pile up in the broker
// or the panel. The add-on stops the moment the page closes. Portable (no LVGL) so it is unit tested.
#include <cstdint>
#include <string_view>

// Frames bigger than this are dropped (the MQTT client's buffer holds the topic and the whole message).
constexpr size_t kMaxFrameBytes = 60 * 1024;

struct Frame {
  uint32_t seq = 0;
  std::string_view jpeg;  // into the payload
};

// False for anything that is not "<digits>\n" followed by a JPEG (FF D8 ...), or is too big.
bool parse_frame(std::string_view payload, Frame* out);

// The doorbell page closes itself `timeout_s` after it appeared (the add-on's timeout, 30 s by default),
// or on a tap. Fires once per page view.
class DoorbellTimer {
 public:
  void start(uint32_t now_ms, uint32_t timeout_s);
  void stop() { armed_ = false; }
  bool armed() const { return armed_; }
  // True once, when the timeout has passed.
  bool due(uint32_t now_ms);

 private:
  bool armed_ = false;
  uint32_t start_ms_ = 0;
  uint32_t timeout_ms_ = 0;
};
