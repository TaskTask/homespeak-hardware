// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// RGB panel + LVGL 9 bring-up, ported from esp32-wireless-thermostat's
// init_display_and_lvgl() (same Sunton ESP32-8048S043C board). The Waveshare ESP32-S3-Touch-LCD-7B
// panel (1024x600, ST7262) uses the same code with its own pins and timings (panel_config() below).
#include "board/display.h"

#include <Arduino.h>

#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace {

constexpr uint32_t kDisplayInitSettleMs = 150;

esp_lcd_panel_handle_t g_panel = nullptr;
SemaphoreHandle_t g_vsync_sem = nullptr;
lv_display_t* g_disp = nullptr;
void* g_fb[2] = {nullptr, nullptr};
volatile const uint16_t* g_front = nullptr;

bool IRAM_ATTR on_vsync(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t*, void*) {
  BaseType_t woken = pdFALSE;
  if (g_vsync_sem != nullptr) xSemaphoreGiveFromISR(g_vsync_sem, &woken);
  return woken == pdTRUE;
}

void flush_cb(lv_display_t* disp, const lv_area_t*, uint8_t* px_map) {
  if (g_panel == nullptr || g_vsync_sem == nullptr) {
    lv_display_flush_ready(disp);
    return;
  }
  if (!lv_display_flush_is_last(disp)) {
    lv_display_flush_ready(disp);
    return;
  }
  // Drain a stale VSYNC so the take below waits for the one after the swap.
  xSemaphoreTake(g_vsync_sem, 0);
  esp_lcd_rgb_panel_restart(g_panel);
  // px_map is one of the panel's own framebuffers, so this is a pointer swap.
  esp_lcd_panel_draw_bitmap(g_panel, 0, 0, kDisplayWidth, kDisplayHeight, px_map);
  xSemaphoreTake(g_vsync_sem, pdMS_TO_TICKS(100));
  g_front = reinterpret_cast<const uint16_t*>(px_map);
  lv_display_flush_ready(disp);
}

uint32_t tick_cb() { return millis(); }

esp_lcd_rgb_panel_config_t panel_config() {
  esp_lcd_rgb_panel_config_t cfg = {};
  cfg.clk_src = LCD_CLK_SRC_DEFAULT;
#if defined(NS_BOARD_WAVESHARE_7B)
  // Waveshare ESP32-S3-Touch-LCD-7B. Timings, pins and bounce buffer from Waveshare's demo
  // rgb_lcd_port.{h,cpp} (github.com/waveshareteam/ESP32-S3-Touch-LCD-7B, examples/Arduino/examples/
  // 15_LVGL_SLIDER), pins cross-checked against the wiki's "LCD port" table. 30 MHz is their figure
  // (wiki: "PCLK rate of 30 MHz"); about 33 Hz refresh with these porches.
  cfg.timings.pclk_hz = 30000000;
  cfg.timings.h_res = kDisplayWidth;
  cfg.timings.v_res = kDisplayHeight;
  cfg.timings.hsync_pulse_width = 162;
  cfg.timings.hsync_back_porch = 152;
  cfg.timings.hsync_front_porch = 48;
  cfg.timings.vsync_pulse_width = 45;
  cfg.timings.vsync_back_porch = 13;
  cfg.timings.vsync_front_porch = 3;
  cfg.timings.flags.pclk_active_neg = 1;

  cfg.data_width = 16;
  cfg.de_gpio_num = 5;
  cfg.pclk_gpio_num = 7;
  cfg.vsync_gpio_num = 3;
  cfg.hsync_gpio_num = 46;
  cfg.disp_gpio_num = -1;  // DISP is the IO expander's EXIO2 (board/backlight.cpp)

  // Data bits 0-15 = B3-B7, G2-G7, R3-R7 (RGB565, blue in the low bits).
  const int pins[16] = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40};
  for (size_t i = 0; i < 16; ++i) cfg.data_gpio_nums[i] = pins[i];

  cfg.flags.fb_in_psram = 1;
  cfg.bounce_buffer_size_px = 10 * kDisplayWidth;  // Waveshare's 10 lines (2 x 20 KB internal RAM)
  cfg.num_fbs = 2;
  return cfg;
#elif defined(NS_BOARD_CROWPANEL_7)
  // Elecrow CrowPanel 7.0 (basic, ESP32-S3-WROOM-1-N4R8). Pins and timings from the crowpanel-7 build
  // of rgregg/marina-board-screen (tested on a v3.0 board): the Sunton 7" (8048S070) data pins, but
  // PCLK on GPIO 0 and its own porches. 15 MHz with these porches is about 30 Hz.
  cfg.timings.pclk_hz = 15000000;
  cfg.timings.h_res = kDisplayWidth;
  cfg.timings.v_res = kDisplayHeight;
  cfg.timings.hsync_front_porch = 40;
  cfg.timings.hsync_pulse_width = 48;
  cfg.timings.hsync_back_porch = 40;
  cfg.timings.vsync_front_porch = 1;
  cfg.timings.vsync_pulse_width = 31;
  cfg.timings.vsync_back_porch = 13;
  cfg.timings.flags.pclk_active_neg = 1;

  cfg.data_width = 16;
  cfg.de_gpio_num = 41;
  cfg.pclk_gpio_num = 0;  // also the BOOT button: read it before this (src/main.cpp)
  cfg.vsync_gpio_num = 40;
  cfg.hsync_gpio_num = 39;
  cfg.disp_gpio_num = -1;

  // Data bits 0-15 = B0-B4, G0-G5, R0-R4 (RGB565, blue in the low bits).
  const int pins[16] = {15, 7, 6, 5, 4, 9, 46, 3, 8, 16, 1, 14, 21, 47, 48, 45};
  for (size_t i = 0; i < 16; ++i) cfg.data_gpio_nums[i] = pins[i];

  cfg.flags.fb_in_psram = 1;
  cfg.bounce_buffer_size_px = 10 * kDisplayWidth;  // marina's 10 lines (2 x 16 KB internal RAM)
  cfg.num_fbs = 2;
  return cfg;
#else
  cfg.timings.pclk_hz = 14000000;
  cfg.timings.h_res = kDisplayWidth;
  cfg.timings.v_res = kDisplayHeight;
  cfg.timings.hsync_back_porch = 8;
  cfg.timings.hsync_front_porch = 8;
  cfg.timings.hsync_pulse_width = 4;
  cfg.timings.vsync_back_porch = 8;
  cfg.timings.vsync_front_porch = 8;
  cfg.timings.vsync_pulse_width = 4;
  cfg.timings.flags.pclk_active_neg = 1;

  cfg.data_width = 16;
  cfg.de_gpio_num = 40;
  cfg.pclk_gpio_num = 42;
  cfg.vsync_gpio_num = 41;
  cfg.hsync_gpio_num = 39;
  cfg.disp_gpio_num = -1;

  // Pin order: R0-R4, G0-G5, B0-B4 (panel uses BGR element order)
  const int pins[16] = {8, 3, 46, 9, 1, 5, 6, 7, 15, 16, 4, 45, 48, 47, 21, 14};
  for (size_t i = 0; i < 16; ++i) cfg.data_gpio_nums[i] = pins[i];

  cfg.flags.fb_in_psram = 1;
  cfg.bounce_buffer_size_px = 4 * kDisplayWidth;
  cfg.num_fbs = 2;
  return cfg;
#endif
}

void log_memory(const char* when) {
  Serial.printf("[mem] %s: psram free %u of %u (largest %u); internal free %u (largest %u), DMA-capable %u\n", when,
                static_cast<unsigned>(ESP.getFreePsram()), static_cast<unsigned>(ESP.getPsramSize()),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)));
}

}  // namespace

bool display_init() {
  esp_lcd_rgb_panel_config_t cfg = panel_config();

  lv_init();
  lv_tick_set_cb(tick_cb);

  delay(kDisplayInitSettleMs);
  const esp_err_t err = esp_lcd_new_rgb_panel(&cfg, &g_panel);
  if (err != ESP_OK) {
    Serial.printf("[display] FATAL: esp_lcd_new_rgb_panel failed (%s), running headless\n", esp_err_to_name(err));
    Serial.printf("[display] psram %u bytes free %u; internal DMA free %u largest %u\n",
                  static_cast<unsigned>(ESP.getPsramSize()), static_cast<unsigned>(ESP.getFreePsram()),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)));
    g_panel = nullptr;
    return false;
  }
  esp_lcd_panel_reset(g_panel);
  esp_lcd_panel_init(g_panel);

  g_vsync_sem = xSemaphoreCreateBinary();
  if (g_vsync_sem == nullptr) {
    Serial.println("[display] FATAL: no VSYNC semaphore, running headless");
    esp_lcd_panel_del(g_panel);
    g_panel = nullptr;
    return false;
  }
  esp_lcd_rgb_panel_event_callbacks_t cbs = {};
  cbs.on_vsync = on_vsync;
  esp_lcd_rgb_panel_register_event_callbacks(g_panel, &cbs, nullptr);

  esp_lcd_rgb_panel_get_frame_buffer(g_panel, 2, &g_fb[0], &g_fb[1]);
  const uint32_t fb_bytes = kDisplayWidth * kDisplayHeight * 2;

  g_disp = lv_display_create(kDisplayWidth, kDisplayHeight);
  lv_display_set_color_format(g_disp, LV_COLOR_FORMAT_RGB565);
  // Full refresh into the panel's two framebuffers, as the thermostat does.
  lv_display_set_buffers(g_disp, g_fb[0], g_fb[1], fb_bytes, LV_DISPLAY_RENDER_MODE_FULL);
  lv_display_set_flush_cb(g_disp, flush_cb);
  log_memory("display up");
  return true;
}

lv_display_t* display_get() { return g_disp; }

const uint16_t* display_front_buffer() { return const_cast<const uint16_t*>(g_front); }
