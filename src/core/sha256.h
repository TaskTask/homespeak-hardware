// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// SHA-256 (FIPS 180-4), portable, for the card cache's item ids (core/card_cache.h). Small and plain: an item is
// hashed once when it is written and once when it is read, a few hundred KB a minute at most.
#include <cstddef>
#include <cstdint>

class Sha256 {
 public:
  Sha256() { reset(); }
  void reset();
  void update(const uint8_t* p, size_t n);
  void finish(uint8_t out[32]);

 private:
  void block(const uint8_t* p);
  uint32_t h_[8];
  uint8_t buf_[64];
  size_t used_ = 0;
  uint64_t bits_ = 0;
};
