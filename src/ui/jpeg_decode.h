// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Baseline JPEG to RGB565 with LVGL's TJpgDec (LV_USE_TJPGD), shared by the doorbell camera (ui/doorbell.cpp)
// and the photo screensaver (ui/photo.cpp). TJpgDec reads baseline only; the server sends nothing else.
#include <cstddef>
#include <cstdint>

namespace ui {

// The picture's size from its header; false if TJpgDec cannot read it.
bool jpeg_size(const uint8_t* jpeg, size_t len, int* w, int* h);

// Decodes into `dst` (dst_w x dst_h RGB565, row after row), the picture centred: one bigger than dst is cropped
// around its centre, and a smaller one leaves the rest of dst as it was.
bool jpeg_decode(const uint8_t* jpeg, size_t len, uint16_t* dst, int dst_w, int dst_h);

}  // namespace ui
