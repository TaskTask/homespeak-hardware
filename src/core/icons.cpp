// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/icons.h"

uint32_t icon_to_mdi(uint32_t nspanel_cp) { return nspanel_cp + 0xF0001u - 0xE000u; }

bool utf8_next(std::string_view s, size_t& i, uint32_t& cp) {
  if (i >= s.size()) return false;
  const unsigned char c0 = static_cast<unsigned char>(s[i]);
  size_t n;
  if (c0 < 0x80) {
    cp = c0;
    n = 1;
  } else if ((c0 & 0xE0) == 0xC0) {
    cp = c0 & 0x1F;
    n = 2;
  } else if ((c0 & 0xF0) == 0xE0) {
    cp = c0 & 0x0F;
    n = 3;
  } else if ((c0 & 0xF8) == 0xF0) {
    cp = c0 & 0x07;
    n = 4;
  } else {
    return false;
  }
  if (i + n > s.size()) return false;
  for (size_t k = 1; k < n; ++k) {
    const unsigned char ck = static_cast<unsigned char>(s[i + k]);
    if ((ck & 0xC0) != 0x80) return false;
    cp = (cp << 6) | (ck & 0x3F);
  }
  i += n;
  return true;
}
