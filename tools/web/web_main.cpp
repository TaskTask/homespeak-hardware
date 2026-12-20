// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The firmware's UI in a browser: src/ui and src/core built with Emscripten, with no display, touch or
// network (tools/web/README.md). The host page feeds it what the add-on sends on cmnd/<panel>/CustomSend
// and copies the frame to a canvas. One build per panel geometry (core/screen.h); the board's fonts are
// handed over at runtime, so the 4.3" Sunton and the CrowPanel (both 800x480) share a build.
//
// C API (all exported with a leading underscore by Emscripten):
//   ns_width(), ns_height()          the panel size this build draws
//   ns_set_font(face, ptr, size)     0 Roboto Regular, 1 Roboto Medium, 2 MDI, 3 the Homespeak wordmark;
//                                    ptr from malloc, kept
//   ns_init()                        after the fonts: starts LVGL and shows the startup page
//   ns_reset()                       forgets everything the add-on sent (a fresh boot)
//   ns_feed(payload)                 one add-on payload, e.g. "pageType~cardGrid"
//   ns_open_detail(page, entity)     the panel opens popupLight / popupShutter itself, as a tap does
//   ns_set_layout(density, home)     the list pages' density (0 comfortable, 1 compact) and the home layout (0 classic, 1 split)
//   ns_image(ptr, size)              a doorbell camera frame or a photo (a baseline JPEG) for the doorbell or photo page; 1 if drawn
//   ns_advance(ms)                   moves the clock on and runs LVGL's timers
//   ns_frame()                       draws and returns the RGBA frame (width*height*4 bytes)
//   ns_touch(x, y, pressed)          a finger at (x, y), or lifted
//   ns_events()                      the events the UI sent since the last call, newline-separated
//   ns_lint()                        labels drawn outside the screen or cut off, one per line ("" = none)
#include <emscripten/emscripten.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <lvgl.h>

#include "core/layout.h"
#include "core/page_model.h"
#include "core/protocol.h"
#include "core/screen.h"
#include "tools/render/lint.h"  // NOLINT: built from the repository root
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/ui_internal.h"

// The climate page's mode memory lives in the board's NVS.
std::string mode_store_get(const std::string&) { return ""; }
void mode_store_put(const std::string&, const std::string&) {}

// The voice overlay needs the network; nothing to hook here.
namespace ui {
void voice_screen_hooks(lv_obj_t*) {}
void voice_home_hooks(lv_obj_t*, lv_obj_t*, const Scale&, const Rect&) {}
}  // namespace ui

namespace {

std::vector<uint8_t> g_rgba(kDisplayWidth* kDisplayHeight * 4);
std::vector<uint16_t> g_buf(kDisplayWidth* kDisplayHeight);
uint32_t g_ms = 0;
lv_display_t* g_disp = nullptr;
PanelState g_state;
std::string g_events;
std::string g_text;  // ns_events / ns_lint result, kept until the next call
int g_touch_x = 0, g_touch_y = 0;
bool g_touch_down = false;

void flush_cb(lv_display_t* disp, const lv_area_t* area, uint8_t* px) {
  const auto* src = reinterpret_cast<const uint16_t*>(px);
  const int w = lv_area_get_width(area);
  for (int y = area->y1; y <= area->y2; ++y) {
    uint8_t* out = &g_rgba[(y * kDisplayWidth + area->x1) * 4];
    for (int x = area->x1; x <= area->x2; ++x) {
      const uint16_t c = src[(y - area->y1) * w + (x - area->x1)];
      *out++ = static_cast<uint8_t>(((c >> 11) & 0x1F) * 255 / 31);
      *out++ = static_cast<uint8_t>(((c >> 5) & 0x3F) * 255 / 63);
      *out++ = static_cast<uint8_t>((c & 0x1F) * 255 / 31);
      *out++ = 255;
    }
  }
  lv_display_flush_ready(disp);
}

void touch_cb(lv_indev_t*, lv_indev_data_t* data) {
  data->point.x = g_touch_x;
  data->point.y = g_touch_y;
  data->state = g_touch_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void step(uint32_t ms) {
  // LVGL's timers expect time to pass in small steps (gestures, debounces, animations).
  while (ms > 0) {
    const uint32_t d = ms > 20 ? 20 : ms;
    g_ms += d;
    ms -= d;
    ui_render(g_ms);
    lv_timer_handler();
  }
}

}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE int ns_width() { return kDisplayWidth; }
EMSCRIPTEN_KEEPALIVE int ns_height() { return kDisplayHeight; }

EMSCRIPTEN_KEEPALIVE void ns_set_font(int face, const uint8_t* data, int size) {
  if (face < 0 || face > 3 || data == nullptr || size <= 0) return;
  theme_set_font_data(static_cast<FontFace>(face), data, static_cast<size_t>(size));
}

EMSCRIPTEN_KEEPALIVE void ns_init() {
  if (g_disp != nullptr) return;
  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return g_ms; });
  g_disp = lv_display_create(kDisplayWidth, kDisplayHeight);
  lv_display_set_buffers(g_disp, g_buf.data(), nullptr, g_buf.size() * 2, LV_DISPLAY_RENDER_MODE_FULL);
  lv_display_set_flush_cb(g_disp, flush_cb);
  lv_indev_t* touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, touch_cb);
  ui_init(&g_state, [](const std::string& ev) {
    g_events.append(ev);
    g_events.push_back('\n');
  });
}

EMSCRIPTEN_KEEPALIVE void ns_reset() {
  g_state = PanelState();
  ui::request_rebuild();
  ui_render_now(g_ms);
}

EMSCRIPTEN_KEEPALIVE void ns_feed(const char* payload) {
  if (payload == nullptr || g_disp == nullptr) return;
  g_state.apply(parse_command(payload));
  ui_render_now(g_ms);
}

EMSCRIPTEN_KEEPALIVE void ns_open_detail(const char* page, const char* entity) {
  if (page == nullptr || entity == nullptr || g_disp == nullptr) return;
  g_state.open_detail(page, entity);
  ui_render_now(g_ms);
}

// The list pages' density (0 comfortable, 1 compact) and the home page's layout (0 classic, 1 split): Homespeak's
// screen settings, protocol 2 screen keys 5 and 6 (core/screen.h).
EMSCRIPTEN_KEEPALIVE void ns_set_layout(int density, int home) {
  if (g_disp == nullptr) return;
  g_state.set_density(density == 1 ? Density::Compact : Density::Comfortable);
  g_state.set_home_layout(home == 1 ? HomeLayout::Split : HomeLayout::Classic);
  ui_render_now(g_ms);
}

EMSCRIPTEN_KEEPALIVE int ns_image(const uint8_t* jpeg, int size) {
  if (jpeg == nullptr || size <= 0 || g_disp == nullptr) return 0;
  const size_t n = static_cast<size_t>(size);
  return ui_photo_frame(jpeg, n, 1, lv_tick_get()) || ui_doorbell_frame(jpeg, n) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void ns_advance(int ms) {
  if (g_disp != nullptr && ms > 0) step(static_cast<uint32_t>(ms));
}

EMSCRIPTEN_KEEPALIVE const uint8_t* ns_frame() {
  if (g_disp == nullptr) return g_rgba.data();
  ui_render_now(g_ms);
  lv_timer_handler();
  lv_obj_invalidate(lv_screen_active());
  lv_refr_now(g_disp);
  return g_rgba.data();
}

EMSCRIPTEN_KEEPALIVE void ns_touch(int x, int y, int pressed) {
  g_touch_x = x;
  g_touch_y = y;
  g_touch_down = pressed != 0;
}

EMSCRIPTEN_KEEPALIVE const char* ns_events() {
  g_text.swap(g_events);
  g_events.clear();
  return g_text.c_str();
}

EMSCRIPTEN_KEEPALIVE const char* ns_lint() {
  g_text.clear();
  for (const std::string& problem : render_lint(lv_screen_active())) {
    g_text.append(problem);
    g_text.push_back('\n');
  }
  return g_text.c_str();
}

}  // extern "C"
