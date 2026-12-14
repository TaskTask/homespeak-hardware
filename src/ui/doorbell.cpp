// cardDoorbell: the doorbell camera, full screen, with a small caption. The add-on shows this page when the
// doorbell rings and streams JPEG frames to it (core/doorbell.h); each is decoded here with LVGL's TJpgDec
// into one RGB565 buffer that an lv_image shows. A tap anywhere, or the add-on's timeout, closes it (bExit:
// the add-on goes back to the page that was showing). No title bar, no navigation, no swipes.
#include <cstring>

#include "core/doorbell.h"
#include "core/protocol.h"
#include "src/libs/tjpgd/tjpgd.h"  // LVGL's copy of ChaN's TJpgDec (LV_USE_TJPGD)
#include "ui/ui_internal.h"

namespace ui {

namespace {

constexpr uint32_t kDoorbellVideo = 0xF0869;  // mdi doorbell-video
constexpr uint32_t kDoorbell = 0xF12E6;       // mdi doorbell

lv_obj_t* g_img = nullptr;          // the frame, on the shown doorbell page
lv_obj_t* g_waiting = nullptr;      // shown until the first frame
uint16_t* g_pixels = nullptr;       // the decoded frame, RGB565, g_w x g_h
int g_w = 0, g_h = 0;
lv_image_dsc_t g_dsc;
DoorbellTimer g_timer;
uint32_t g_view = 0;  // PanelState::view() the timer was started for
bool g_shown = false;
bool g_closing = false;

void close_cb(lv_event_t*) {
  if (g_closing) return;
  g_closing = true;  // once: the add-on answers with the page to go back to
  g_timer.stop();
  send(ev_button("cardDoorbell", "bExit"));
}

// TJpgDec reads the JPEG from memory.
struct Source {
  const uint8_t* data;
  size_t size, pos;
  int ox, oy;  // where the image's (0,0) lands in the buffer (negative crops a frame bigger than the panel)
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
  const auto* rgb = static_cast<const uint8_t*>(bitmap);
  const int bw = r->right - r->left + 1;
  for (int y = r->top; y <= r->bottom; ++y) {
    const int dy = y + src->oy;
    const uint8_t* p = rgb + (y - r->top) * bw * 3;
    if (dy < 0 || dy >= g_h) continue;
    uint16_t* row = g_pixels + dy * g_w;
    for (int x = r->left; x <= r->right; ++x, p += 3) {
      const int dx = x + src->ox;
      if (dx < 0 || dx >= g_w) continue;
      row[dx] = static_cast<uint16_t>(((p[2] & 0xF8) << 8) | ((p[1] & 0xFC) << 3) | (p[0] >> 3));
    }
  }
  return 1;
}

// A buffer for a w x h frame (at most the panel), kept between frames of the same size.
// Drops the frame buffer, first taking it off the image so nothing can draw from freed memory.
void free_buffer() {
  if (g_img != nullptr) lv_image_set_src(g_img, nullptr);
  if (g_waiting != nullptr) lv_obj_remove_flag(g_waiting, LV_OBJ_FLAG_HIDDEN);
  std::memset(&g_dsc, 0, sizeof(g_dsc));
  lv_free(g_pixels);
  g_pixels = nullptr;
  g_w = g_h = 0;
}

bool ensure_buffer(int w, int h) {
  if (g_pixels != nullptr && g_w == w && g_h == h) return true;
  free_buffer();
  g_pixels = static_cast<uint16_t*>(lv_malloc(static_cast<size_t>(w) * h * 2));  // PSRAM on the boards
  if (g_pixels == nullptr) return false;
  g_w = w;
  g_h = h;
  std::memset(&g_dsc, 0, sizeof(g_dsc));
  g_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  g_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
  g_dsc.header.w = static_cast<uint32_t>(w);
  g_dsc.header.h = static_cast<uint32_t>(h);
  g_dsc.header.stride = static_cast<uint32_t>(w) * 2;
  g_dsc.data_size = static_cast<uint32_t>(w) * h * 2;
  g_dsc.data = reinterpret_cast<const uint8_t*>(g_pixels);
  return true;
}

bool decode(const uint8_t* jpeg, size_t len) {
  static uint8_t pool[4096];  // TJpgDec's work area (about 3.5 KB with JD_FASTDECODE 1)
  JDEC jd;
  Source src{jpeg, len, 0, 0, 0};
  if (jd_prepare(&jd, in_cb, pool, sizeof(pool), &src) != JDR_OK) return false;
  const int w = jd.width < kDisplayWidth ? jd.width : kDisplayWidth;
  const int h = jd.height < kDisplayHeight ? jd.height : kDisplayHeight;
  if (w <= 0 || h <= 0 || !ensure_buffer(w, h)) return false;
  src.ox = (w - jd.width) / 2;  // 0, or a centred crop of a frame bigger than the panel
  src.oy = (h - jd.height) / 2;
  return jd_decomp(&jd, out_cb, 0) == JDR_OK;
}

void show_frame() {
  if (g_img == nullptr || g_pixels == nullptr) return;
  lv_image_set_src(g_img, nullptr);  // the same descriptor again, maybe with a new size: read it afresh
  lv_image_set_src(g_img, &g_dsc);
  lv_obj_center(g_img);
  lv_obj_invalidate(g_img);
  if (g_waiting != nullptr) lv_obj_add_flag(g_waiting, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace

void build_doorbell(lv_obj_t* scr) {
  const Doorbell& d = state().doorbell();
  // A new ring (pageType again) starts the timeout over; a redraw of the same view keeps it.
  const bool new_view = !g_shown || state().view() != g_view;
  g_shown = true;
  if (new_view) {
    g_view = state().view();
    g_closing = false;
    g_timer.start(lv_tick_get(), d.timeout_s);
  }
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(scr, close_cb, LV_EVENT_CLICKED, nullptr);

  g_img = lv_image_create(scr);
  lv_obj_remove_flag(g_img, LV_OBJ_FLAG_CLICKABLE);

  // Until the first frame: the doorbell, and that the camera is on its way.
  g_waiting = ui_box(scr, 0, 0, kDisplayWidth, kDisplayHeight);
  lv_obj_remove_flag(g_waiting, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* icon = ui_icon(g_waiting, S(96), kDoorbellVideo, theme_text_dim());
  lv_obj_align(icon, LV_ALIGN_CENTER, 0, -S(24));
  lv_obj_t* wait = ui_label(g_waiting, ui_font(S(18)), theme_text_dim(), "Waiting for the camera");
  lv_obj_align(wait, LV_ALIGN_CENTER, 0, S(50));

  // The caption: a doorbell and where it rang, bottom left, over the picture.
  lv_obj_t* pill = lv_obj_create(scr);
  lv_obj_remove_style_all(pill);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(pill, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(pill, LV_OPA_60, 0);
  lv_obj_set_style_radius(pill, S(20), 0);
  lv_obj_set_style_pad_hor(pill, S(14), 0);
  lv_obj_set_style_pad_ver(pill, S(6), 0);
  lv_obj_set_style_pad_column(pill, S(8), 0);
  lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui_icon(pill, S(22), kDoorbell, lv_color_white());
  const std::string caption = d.caption.empty() ? std::string("Doorbell") : d.caption;
  lv_obj_t* text = ui_label(pill, ui_font_medium(S(20)), lv_color_white(), keep(caption));
  lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_max_width(text, kDisplayWidth / 2, 0);
  lv_obj_align(pill, LV_ALIGN_BOTTOM_LEFT, S(12), -S(12));

  // A close mark top right (a tap anywhere closes too).
  lv_obj_t* close = ui_icon(scr, S(26), mdi::kClose, lv_color_white());
  lv_obj_set_style_bg_color(close, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(close, LV_OPA_50, 0);
  lv_obj_set_style_radius(close, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_all(close, S(6), 0);
  lv_obj_remove_flag(close, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(close, LV_ALIGN_TOP_RIGHT, -S(12), S(12));

  // A redraw keeps the last frame (the camera is the same).
  show_frame();
}

void doorbell_loop(uint32_t now_ms) {
  (void)now_ms;
  if (g_shown && g_timer.due(lv_tick_get())) close_cb(nullptr);
}

void doorbell_page_left() {
  if (!g_shown) return;
  g_shown = false;
  g_timer.stop();
  free_buffer();  // 0.75 MB (1.2 MB on the 7B) of PSRAM, back until the next ring
  g_img = nullptr;
  g_waiting = nullptr;
}

bool doorbell_shown() { return g_shown; }

}  // namespace ui

bool ui_doorbell_frame(const uint8_t* jpeg, size_t len) {
  if (!ui::doorbell_shown() || jpeg == nullptr || len == 0) return false;
  if (!ui::decode(jpeg, len)) return false;
  ui::show_frame();
  return true;
}
