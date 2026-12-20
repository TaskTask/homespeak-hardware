// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/doorbell.h"

bool parse_frame(std::string_view payload, Frame* out) {
  if (payload.size() > kMaxFrameBytes) return false;
  const size_t nl = payload.find('\n');
  if (nl == std::string_view::npos || nl == 0 || nl > 10) return false;
  uint64_t seq = 0;
  for (size_t i = 0; i < nl; ++i) {
    const char c = payload[i];
    if (c < '0' || c > '9') return false;
    seq = seq * 10 + static_cast<uint64_t>(c - '0');
  }
  if (seq > 0xFFFFFFFFull) return false;
  const std::string_view jpeg = payload.substr(nl + 1);
  if (jpeg.size() < 4 || static_cast<uint8_t>(jpeg[0]) != 0xFF || static_cast<uint8_t>(jpeg[1]) != 0xD8) return false;
  out->seq = static_cast<uint32_t>(seq);
  out->jpeg = jpeg;
  return true;
}

void DoorbellTimer::start(uint32_t now_ms, uint32_t timeout_s) {
  armed_ = timeout_s > 0;
  start_ms_ = now_ms;
  timeout_ms_ = timeout_s * 1000u;
}

bool DoorbellTimer::due(uint32_t now_ms) {
  if (!armed_ || now_ms - start_ms_ < timeout_ms_) return false;
  armed_ = false;
  return true;
}
