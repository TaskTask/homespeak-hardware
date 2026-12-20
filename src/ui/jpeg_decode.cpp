// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "ui/jpeg_decode.h"

#include <cstring>

#include "src/libs/tjpgd/tjpgd.h"  // LVGL's copy of ChaN's TJpgDec

namespace ui {

namespace {

struct Source {
  const uint8_t* data;
  size_t size, pos;
  uint16_t* dst;
  int dw, dh;
  int ox, oy;  // where the picture's (0,0) lands in dst (negative crops one bigger than dst)
};

size_t in_cb(JDEC* jd, uint8_t* buf, size_t n) {
  auto* src = static_cast<Source*>(jd->device);
  const size_t left = src->size - src->pos;
  if (n > left) n = left;
  if (buf != nullptr) std::memcpy(buf, src->data + src->pos, n);
  src->pos += n;
  return n;
}

// One MCU block (24-bit, JD_FORMAT 0; LVGL's copy writes it in LVGL's byte order, B G R) into the RGB565
// buffer, clipped to it.
int out_cb(JDEC* jd, void* bitmap, JRECT* r) {
  const auto* src = static_cast<const Source*>(jd->device);
  if (src->dst == nullptr) return 1;
  const auto* rgb = static_cast<const uint8_t*>(bitmap);
  const int bw = r->right - r->left + 1;
  for (int y = r->top; y <= r->bottom; ++y) {
    const int dy = y + src->oy;
    const uint8_t* p = rgb + (y - r->top) * bw * 3;
    if (dy < 0 || dy >= src->dh) continue;
    uint16_t* row = src->dst + dy * src->dw;
    for (int x = r->left; x <= r->right; ++x, p += 3) {
      const int dx = x + src->ox;
      if (dx < 0 || dx >= src->dw) continue;
      row[dx] = static_cast<uint16_t>(((p[2] & 0xF8) << 8) | ((p[1] & 0xFC) << 3) | (p[0] >> 3));
    }
  }
  return 1;
}

uint8_t g_pool[4096];  // TJpgDec's work area (about 3.5 KB with JD_FASTDECODE 1), in internal RAM

}  // namespace

bool jpeg_size(const uint8_t* jpeg, size_t len, int* w, int* h) {
  if (jpeg == nullptr || len < 4) return false;
  JDEC jd;
  Source src{jpeg, len, 0, nullptr, 0, 0, 0, 0};
  if (jd_prepare(&jd, in_cb, g_pool, sizeof(g_pool), &src) != JDR_OK) return false;
  *w = jd.width;
  *h = jd.height;
  return true;
}

bool jpeg_decode(const uint8_t* jpeg, size_t len, uint16_t* dst, int dst_w, int dst_h) {
  if (jpeg == nullptr || len < 4 || dst == nullptr || dst_w <= 0 || dst_h <= 0) return false;
  JDEC jd;
  Source src{jpeg, len, 0, dst, dst_w, dst_h, 0, 0};
  if (jd_prepare(&jd, in_cb, g_pool, sizeof(g_pool), &src) != JDR_OK) return false;
  src.ox = (dst_w - static_cast<int>(jd.width)) / 2;
  src.oy = (dst_h - static_cast<int>(jd.height)) / 2;
  return jd_decomp(&jd, out_cb, 0) == JDR_OK;
}

}  // namespace ui
