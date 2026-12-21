// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// cardPhoto: the photo screensaver (Homespeak, protocol 2 page type 8). The server sends each photo as one
// `frame` (a baseline JPEG it made for this board, with a dark band baked into its bottom); it is decoded into
// the back of two RGB565 buffers in PSRAM while the front one shows, then the two swap with the page's
// transition: a dip of the backlight (0.3 s down, swap, 0.3 s up), a cross-fade, or a cut. The 7B has room for one
// buffer (core/screen.h kPhotoBuffers): the photo is decoded into it and shown at the dip's dark point, and a
// cross-fade dips instead. The swap waits while a
// voice reply covers the screen. The screen acks a photo (frameAck) once it is on the panel, so the server sends
// the next one only after that. The clock and date are the screen's own (as on the screensaver), bottom left;
// the weather, when the photo was taken and where, bottom right. A tap anywhere is the screensaver's: bExit, on
// lift. A swipe across (core/interaction.h TouchGate, 70 px) asks for the next photo (right to left) or the one
// before (left to right) and stays here: buttonPress2 screensaver,swipe,next|prev (protocol 2: a tap message).
#include <cstring>

#include "core/clock_source.h"
#include "ui/jpeg_decode.h"
#include "ui/timer_screens.h"
#include "ui/ui_internal.h"

namespace ui {

namespace {

constexpr uint32_t kDipMs = 300;   // each way
constexpr uint32_t kFadeMs = 800;

enum class Phase : uint8_t { Idle, Pending, DimDown, DimUp, Fading };

uint16_t* g_buf[2] = {nullptr, nullptr};  // kDisplayWidth x kDisplayHeight RGB565 each, from lv_malloc (PSRAM)
lv_image_dsc_t g_dsc[2];
int g_front = 0;            // the buffer on the panel
bool g_have_front = false;  // a photo has been shown since the page opened
Phase g_phase = Phase::Idle;
uint32_t g_phase_ms = 0;
uint32_t g_seq = 0;         // the frame being shown (acked when it is up)
bool g_ack_due = false;
uint32_t g_ack_seq = 0;
bool g_shown = false;
bool g_hold = false;        // a voice reply covers the screen (ui_photo_hold)

lv_obj_t* g_img = nullptr;   // the front photo
lv_obj_t* g_next = nullptr;  // the next photo, over it while cross-fading
lv_obj_t* g_time = nullptr;
lv_obj_t* g_ampm = nullptr;
lv_obj_t* g_date = nullptr;
lv_obj_t* g_alarm = nullptr;  // the next alarm within 12 hours (#94), over the time

void describe(int i) {
  std::memset(&g_dsc[i], 0, sizeof(g_dsc[i]));
  g_dsc[i].header.magic = LV_IMAGE_HEADER_MAGIC;
  g_dsc[i].header.cf = LV_COLOR_FORMAT_RGB565;
  g_dsc[i].header.w = static_cast<uint32_t>(kDisplayWidth);
  g_dsc[i].header.h = static_cast<uint32_t>(kDisplayHeight);
  g_dsc[i].header.stride = static_cast<uint32_t>(kDisplayWidth) * 2;
  g_dsc[i].data_size = static_cast<uint32_t>(kDisplayWidth) * kDisplayHeight * 2;
  g_dsc[i].data = reinterpret_cast<const uint8_t*>(g_buf[i]);
}

bool ensure_buffers() {
  const size_t n = static_cast<size_t>(kDisplayWidth) * kDisplayHeight * 2;
  for (int i = 0; i < kPhotoBuffers; ++i) {
    if (g_buf[i] != nullptr) continue;
    g_buf[i] = static_cast<uint16_t*>(lv_malloc(n));
    if (g_buf[i] == nullptr) return false;
    std::memset(g_buf[i], 0, n);
    describe(i);
  }
  return true;
}

void free_buffers() {
  if (g_img != nullptr) lv_image_set_src(g_img, nullptr);
  if (g_next != nullptr) lv_image_set_src(g_next, nullptr);
  for (int i = 0; i < 2; ++i) {
    lv_free(g_buf[i]);
    g_buf[i] = nullptr;
  }
  g_have_front = false;
}

void show_src(lv_obj_t* img, int i) {
  if (img == nullptr) return;
  lv_image_set_src(img, nullptr);  // the same descriptor with new pixels: read it afresh
  if (g_buf[i] != nullptr) lv_image_set_src(img, &g_dsc[i]);
  lv_obj_invalidate(img);
}

void swap() {
  if (kPhotoBuffers == 2) g_front = 1 - g_front;  // with one, the new photo is already in it
  g_have_front = true;
  show_src(g_img, g_front);
  if (g_next != nullptr) lv_obj_add_flag(g_next, LV_OBJ_FLAG_HIDDEN);
}

void done() {
  g_phase = Phase::Idle;
  g_ack_due = true;
  g_ack_seq = g_seq;
}

void set_clock() {
  const Screensaver& s = state().screensaver();
  const Photo& p = state().photo();
  if (g_time != nullptr && g_ampm != nullptr) {
    std::string main, ampm;
    split_ampm(s.time, &main, &ampm);
    lv_label_set_text(g_time, p.show_time ? main.c_str() : "");
    lv_label_set_text(g_ampm, p.show_time ? ampm.c_str() : "");
    lv_obj_align_to(g_ampm, g_time, LV_ALIGN_OUT_RIGHT_BOTTOM, P(6), -P(12));
  }
  if (g_date != nullptr) lv_label_set_text(g_date, p.show_date ? s.date.c_str() : "");
}

lv_obj_t* shadowed(lv_obj_t* label) {
  // White text over the photo's dark band; a soft shadow keeps it readable where the band is light.
  lv_obj_set_style_text_color(label, lv_color_white(), 0);
  return label;
}

}  // namespace

void build_photo(lv_obj_t* scr) {
  const Photo& p = state().photo();
  g_shown = true;
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);

  g_img = lv_image_create(scr);
  lv_obj_remove_flag(g_img, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(g_img, 0, 0);
  g_next = lv_image_create(scr);
  lv_obj_remove_flag(g_next, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(g_next, 0, 0);
  lv_obj_add_flag(g_next, LV_OBJ_FLAG_HIDDEN);
  if (g_have_front) show_src(g_img, g_front);
  if (g_phase == Phase::Fading && kPhotoBuffers == 2) {
    show_src(g_next, 1 - g_front);
    lv_obj_remove_flag(g_next, LV_OBJ_FLAG_HIDDEN);
  }

  // Bottom left: the time, large, and the date under it.
  g_date = shadowed(ui_label(scr, ui_font(P(26)), lv_color_white(), ""));
  lv_obj_align(g_date, LV_ALIGN_BOTTOM_LEFT, P(24), -P(18));
  g_time = shadowed(ui_label(scr, ui_font(P(72)), lv_color_white(), ""));
  lv_obj_align_to(g_time, g_date, LV_ALIGN_OUT_TOP_LEFT, -P(3), P(6));
  g_ampm = shadowed(ui_label(scr, ui_font_medium(P(26)), lv_color_white(), ""));
  set_clock();
  if (!p.show_date) lv_obj_align(g_time, LV_ALIGN_BOTTOM_LEFT, P(20), -P(10));
  g_alarm = timer_ui_alarm_row(scr, P(22), lv_color_white());
  lv_obj_align_to(g_alarm, g_time, LV_ALIGN_OUT_TOP_LEFT, P(4), 0);

  // Bottom right: the weather on top, then when and where the photo was taken, smaller and dimmer. A line with
  // nothing to say is left out.
  lv_obj_t* col = ui_box(scr, 0, 0, kDisplayWidth / 2, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_row(col, P(4), 0);
  lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
  const WeatherSlot& w = p.weather;
  if (w.icon != 0 || !w.value.empty()) {
    lv_obj_t* row = ui_box(col, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, P(8), 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    if (w.icon != 0) ui_icon(row, P(34), w.icon, rgb565_to_lv(w.color));
    if (!w.value.empty()) shadowed(ui_label(row, ui_font(P(30)), lv_color_white(), keep(w.value)));
  }
  std::string info = p.taken;
  if (!p.place.empty()) info += (info.empty() ? "" : "  \xC2\xB7  ") + p.place;  // a middle dot between
  if (!info.empty()) {
    lv_obj_t* l = ui_label(col, ui_font(P(20)), lv_color_hex(0xD8D8D8), keep(info));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_max_width(l, kDisplayWidth / 2, 0);
  }
  lv_obj_align(col, LV_ALIGN_BOTTOM_RIGHT, -P(24), -P(18));
}

void update_photo_clock() {
  set_clock();
  timer_ui_alarm_row_update(g_alarm);
}

void photo_loop(uint32_t now_ms) {
  if (!g_shown) return;
  const uint32_t t = now_ms - g_phase_ms;
  switch (g_phase) {
    case Phase::Pending: {
      if (g_hold) return;  // a voice reply is up: the photo waits for it
      int transition = g_have_front ? state().photo().transition : 0;  // the first one just appears
      // One buffer (the 7B): no old photo to fade from, so a cross-fade dips instead. The new photo is already in the
      // buffer; nothing redraws the image until swap(), at the dark point.
      if (kPhotoBuffers == 1 && transition == 2) transition = 1;
      g_phase_ms = now_ms;
      if (transition == 1) {
        g_phase = Phase::DimDown;
      } else if (transition == 2 && g_next != nullptr) {
        show_src(g_next, 1 - g_front);
        lv_obj_set_style_opa(g_next, LV_OPA_TRANSP, 0);
        lv_obj_remove_flag(g_next, LV_OBJ_FLAG_HIDDEN);
        g_phase = Phase::Fading;
      } else {
        swap();
        done();
      }
      break;
    }
    case Phase::DimDown:
      if (t >= kDipMs) {
        swap();
        g_phase = Phase::DimUp;
        g_phase_ms = now_ms;
      }
      break;
    case Phase::DimUp:
      if (t >= kDipMs) done();
      break;
    case Phase::Fading:
      if (t >= kFadeMs) {
        lv_obj_set_style_opa(g_next, LV_OPA_COVER, 0);
        swap();
        lv_obj_set_style_opa(g_next, LV_OPA_TRANSP, 0);
        done();
      } else if (g_next != nullptr) {
        lv_obj_set_style_opa(g_next, static_cast<lv_opa_t>(t * 255 / kFadeMs), 0);
      }
      break;
    case Phase::Idle:
      break;
  }
}

void photo_page_left() {
  if (!g_shown) return;
  g_shown = false;
  free_buffers();  // 1.5 MB of PSRAM (1.2 MB on the 7B) back
  g_phase = Phase::Idle;
  g_ack_due = false;
  g_img = g_next = g_time = g_ampm = g_date = nullptr;
}

bool photo_shown() { return g_shown; }

}  // namespace ui

bool ui_photo_frame(const uint8_t* jpeg, size_t len, uint32_t seq, uint32_t now_ms) {
  using namespace ui;
  if (!g_shown || jpeg == nullptr || len == 0) return false;
  if (g_phase == Phase::DimDown || g_phase == Phase::DimUp || g_phase == Phase::Fading) return false;
  if (!ensure_buffers()) return false;
  const int back = kPhotoBuffers == 2 ? 1 - g_front : g_front;
  int w = 0, h = 0;
  if (!jpeg_size(jpeg, len, &w, &h)) return false;
  if (w < kDisplayWidth || h < kDisplayHeight) {
    std::memset(g_buf[back], 0, static_cast<size_t>(kDisplayWidth) * kDisplayHeight * 2);  // black around it
  }
  if (!jpeg_decode(jpeg, len, g_buf[back], kDisplayWidth, kDisplayHeight)) return false;
  g_seq = seq;
  g_phase = Phase::Pending;
  g_phase_ms = now_ms;
  return true;
}

bool ui_photo_take_ack(uint32_t* seq) {
  if (!ui::g_ack_due) return false;
  ui::g_ack_due = false;
  *seq = ui::g_ack_seq;
  return true;
}

void ui_photo_hold(bool hold) { ui::g_hold = hold; }

uint8_t ui_photo_dim(uint32_t now_ms) {
  using namespace ui;
  if (!g_shown) return 255;
  const uint32_t t = now_ms - g_phase_ms;
  if (g_phase == Phase::DimDown) return static_cast<uint8_t>(t >= kDipMs ? 0 : 255 - t * 255 / kDipMs);
  if (g_phase == Phase::DimUp) return static_cast<uint8_t>(t >= kDipMs ? 255 : t * 255 / kDipMs);
  return 255;
}
