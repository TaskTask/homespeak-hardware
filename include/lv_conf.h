// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// LVGL 9 configuration for the nightstand screen. Anything not set here takes
// LVGL's default from lv_conf_internal.h.
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565

// On the board, LVGL allocates from PSRAM (board/lv_mem_psram.cpp). The C library allocator put every allocation
// under CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL (16 KB), i.e. nearly all objects, styles and label texts, in internal
// RAM, the RAM Wi-Fi, lwIP and TLS need; a page change builds the new screen before deleting the old one, so the UI
// churned and fragmented it (voice_dev, 2026-12-14: ~19 KB internal left, largest block 7.7 KB, then off the
// network). Native builds (tests, renders) keep the C library.
#if defined(ESP_PLATFORM)
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CUSTOM
#else
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#endif
// Software renderer colour formats: only those the firmware draws in or from. RGB565 (the panel, canvases, doorbell
// frames), ARGB8888 (LVGL's layers for opacity and transforms), I1 (the setup QR code), A8 (alpha masks). The
// others are left out to save flash (~30 KB on the CrowPanel, whose 4 MB flash leaves little room per OTA slot).
// test/snapshots (tools/render/snapshots.py) draws every page with these settings.
#define LV_DRAW_SW_SUPPORT_RGB565_SWAPPED 0
#define LV_DRAW_SW_SUPPORT_RGB888 0
#define LV_DRAW_SW_SUPPORT_XRGB8888 0
#define LV_DRAW_SW_SUPPORT_ARGB8888_PREMULTIPLIED 0
#define LV_DRAW_SW_SUPPORT_L8 0
#define LV_DRAW_SW_SUPPORT_AL88 0

#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_DEF_REFR_PERIOD 20
#define LV_USE_OS LV_OS_NONE
#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 0
#define LV_FONT_MONTSERRAT_36 0
#define LV_FONT_MONTSERRAT_48 0
#define LV_FONT_DEFAULT &lv_font_montserrat_20

// MDI icons are rendered from a TTF held in flash.
#define LV_USE_TINY_TTF 1
#define LV_TINY_TTF_FILE_SUPPORT 0
#define LV_USE_QRCODE 1
// JPEG decoding (TJpgDec) for the doorbell page's camera frames (ui/doorbell.cpp).
#define LV_USE_TJPGD 1

#endif  // LV_CONF_H
