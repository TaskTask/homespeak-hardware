// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "ui/theme.h"

#include <cstring>
#include <algorithm>
#include <map>

#if defined(NS_FONTS_EXTERNAL)
// The browser build (tools/web): the page hands the TTFs over before the UI starts.
namespace {
const uint8_t* g_font_start[4] = {nullptr, nullptr, nullptr, nullptr};
const uint8_t* g_font_end[4] = {nullptr, nullptr, nullptr, nullptr};
}  // namespace
void theme_set_font_data(FontFace face, const uint8_t* data, size_t size) {
  const int i = static_cast<int>(face);
  g_font_start[i] = data;
  g_font_end[i] = data + size;
}
#define mdi_ttf_start g_font_start[2]
#define mdi_ttf_end g_font_end[2]
#define roboto_regular_start g_font_start[0]
#define roboto_regular_end g_font_end[0]
#define roboto_medium_start g_font_start[1]
#define roboto_medium_end g_font_end[1]
#define brand_wordmark_start g_font_start[3]
#define brand_wordmark_end g_font_end[3]
#else
// TTFs embedded by board_build.embed_files (see platformio.ini).
#if defined(NS_MDI_SUBSET)
// 4 MB boards: the icons listed in assets/mdi_subset.txt (tools/subset_mdi.py).
extern const uint8_t mdi_ttf_start[] asm("_binary_assets_mdi_subset_ttf_start");
extern const uint8_t mdi_ttf_end[] asm("_binary_assets_mdi_subset_ttf_end");
#else
extern const uint8_t mdi_ttf_start[] asm("_binary_assets_mdi_ttf_start");
extern const uint8_t mdi_ttf_end[] asm("_binary_assets_mdi_ttf_end");
#endif
extern const uint8_t roboto_regular_start[] asm("_binary_assets_roboto_regular_ttf_start");
extern const uint8_t roboto_regular_end[] asm("_binary_assets_roboto_regular_ttf_end");
extern const uint8_t roboto_medium_start[] asm("_binary_assets_roboto_medium_ttf_start");
extern const uint8_t roboto_medium_end[] asm("_binary_assets_roboto_medium_ttf_end");
extern const uint8_t brand_wordmark_start[] asm("_binary_assets_brand_wordmark_ttf_start");
extern const uint8_t brand_wordmark_end[] asm("_binary_assets_brand_wordmark_ttf_end");
#endif

namespace {

// clang-format off
const ThemeSpec kThemes[] = {
    // Homespeak: the icon's amber house and deep teal tile (TaskTask/homespeak style.css, dark scheme).
    {"homespeak",
     0xF7C873, 0x123847,
     0xEEF3F4, 0xA3B4B9, 0x667A80,
     0xA8D0DA, 26, 52, 40,
     0x6CC28F, 0xE7B25A, 0xF0905F, 0xFF7A70,
     0x1E5A6E, 0x123847, 0xF7C873, 0x123847,
     0x0F1D22},
    // Classic: Home Assistant blue on neutral grey, the look before the design system.
    {"classic",
     0x03A9F4, 0xFFFFFF,
     0xFFFFFF, 0xA8A8A8, 0x606060,
     0xFFFFFF, 18, 56, 30,
     0x0AAC23, 0xFBB315, 0xF18A59, 0xDC3C3D,
     0x1E5A6E, 0x123847, 0xF7C873, 0x123847,
     0x000000},
};
// clang-format on

const ThemeSpec* g_theme = &kThemes[0];
lv_color_t g_bg = lv_color_make(25, 28, 25);

const lv_font_t* cached(std::map<int, lv_font_t*>& cache, const uint8_t* start, const uint8_t* end, int px,
                        size_t glyph_cache) {
  auto it = cache.find(px);
  if (it != cache.end()) return it->second;
  if (start == nullptr) return LV_FONT_DEFAULT;
  const size_t size = static_cast<size_t>(end - start);
  lv_font_t* f = lv_tiny_ttf_create_data_ex(start, size, px, LV_FONT_KERNING_NORMAL, glyph_cache);
  if (f == nullptr) return LV_FONT_DEFAULT;
  cache[px] = f;
  return f;
}

// The theme's tint over the background, `amount` of 255.
lv_color_t tinted(uint8_t amount) { return lv_color_mix(lv_color_hex(g_theme->tint), g_bg, amount); }

}  // namespace

lv_color_t rgb565_to_lv(uint16_t c) {
  const uint8_t r = static_cast<uint8_t>(((c >> 11) & 0x1F) * 255 / 31);
  const uint8_t g = static_cast<uint8_t>(((c >> 5) & 0x3F) * 255 / 63);
  const uint8_t b = static_cast<uint8_t>((c & 0x1F) * 255 / 31);
  return lv_color_make(r, g, b);
}

const lv_font_t* ui_font(int px) {
  static std::map<int, lv_font_t*> cache;
  return cached(cache, roboto_regular_start, roboto_regular_end, px, 128);
}

const lv_font_t* ui_font_medium(int px) {
  static std::map<int, lv_font_t*> cache;
  return cached(cache, roboto_medium_start, roboto_medium_end, px, 128);
}

const lv_font_t* ui_font_brand(int px) {
  static std::map<int, lv_font_t*> cache;
  if (brand_wordmark_start == nullptr) return ui_font_medium(px);
  return cached(cache, brand_wordmark_start, brand_wordmark_end, px, 16);
}

const lv_font_t* ui_icon_font(int px) {
  static std::map<int, lv_font_t*> cache;
  return cached(cache, mdi_ttf_start, mdi_ttf_end, px, 32);
}

std::string utf8_encode(uint32_t cp) {
  std::string s;
  if (cp < 0x80) {
    s.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
  return s;
}

void theme_set_background(uint16_t rgb565) { g_bg = rgb565_to_lv(rgb565); }
bool theme_select(const char* id) {
  for (const ThemeSpec& t : kThemes) {
    if (id != nullptr && std::strcmp(t.id, id) == 0) {
      g_theme = &t;
      return true;
    }
  }
  return false;
}
const ThemeSpec& theme_spec() { return *g_theme; }
lv_color_t theme_hex(uint32_t rgb) { return lv_color_hex(rgb); }
lv_color_t theme_bg() { return g_bg; }
lv_color_t theme_surface() { return tinted(g_theme->surface_mix); }
lv_color_t theme_surface_pressed() { return tinted(g_theme->pressed_mix); }
lv_color_t theme_line() { return tinted(g_theme->line_mix); }
lv_color_t theme_text() { return lv_color_hex(g_theme->text); }
lv_color_t theme_text_dim() { return lv_color_hex(g_theme->text_dim); }
lv_color_t theme_text_faint() { return lv_color_hex(g_theme->text_faint); }
lv_color_t theme_accent() { return lv_color_hex(g_theme->accent); }
lv_color_t theme_on_accent() { return lv_color_hex(g_theme->on_accent); }
lv_color_t theme_ok() { return lv_color_hex(g_theme->ok); }
lv_color_t theme_warn() { return lv_color_hex(g_theme->warn); }
lv_color_t theme_serious() { return lv_color_hex(g_theme->serious); }
lv_color_t theme_bad() { return lv_color_hex(g_theme->bad); }
lv_color_t theme_boot_bg() { return lv_color_hex(g_theme->boot_bg); }
lv_color_t theme_boot_surface() {
  return lv_color_mix(lv_color_hex(g_theme->tint), lv_color_hex(g_theme->boot_bg), g_theme->surface_mix);
}
lv_color_t theme_boot_line() {
  return lv_color_mix(lv_color_hex(g_theme->tint), lv_color_hex(g_theme->boot_bg), g_theme->line_mix);
}

lv_obj_t* ui_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text ? text : "");
  return l;
}

bool ui_has_icon(uint32_t mdi) {
  lv_font_glyph_dsc_t dsc;
  return mdi != 0 && lv_font_get_glyph_dsc(ui_icon_font(32), &dsc, mdi, 0);
}

lv_obj_t* ui_icon(lv_obj_t* parent, int px, uint32_t mdi, lv_color_t color) {
  const lv_font_t* font = ui_icon_font(px);
  // An icon missing from the font (a 4 MB board's subset) draws as nothing, not as a box.
  lv_font_glyph_dsc_t dsc;
  const bool have = mdi != 0 && lv_font_get_glyph_dsc(font, &dsc, mdi, 0);
  const std::string s = have ? utf8_encode(mdi) : std::string();
  lv_obj_t* l = ui_label(parent, font, color, s.c_str());
  lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
  return l;
}

lv_obj_t* ui_box(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t* ui_surface(lv_obj_t* parent, int x, int y, int w, int h, int radius_px) {
  lv_obj_t* o = ui_box(parent, x, y, w, h);
  lv_obj_set_style_radius(o, radius_px, 0);
  lv_obj_set_style_bg_color(o, theme_surface(), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(o, theme_line(), 0);
  lv_obj_set_style_border_width(o, 1, 0);
  return o;
}

void ui_pressable(lv_obj_t* obj) {
  // Shared, built once: a transition is a few bytes, kept for the program's life.
  static const lv_style_prop_t kProps[] = {LV_STYLE_BG_COLOR, LV_STYLE_BORDER_COLOR, LV_STYLE_PROP_INV};
  static lv_style_transition_dsc_t to_pressed, to_released;
  static bool ready = false;
  if (!ready) {
    ready = true;
    lv_style_transition_dsc_init(&to_pressed, kProps, lv_anim_path_ease_out, kPressMs, 0, nullptr);
    lv_style_transition_dsc_init(&to_released, kProps, lv_anim_path_ease_out, kReleaseMs, 0, nullptr);
  }
  lv_obj_set_style_transition(obj, &to_released, 0);
  lv_obj_set_style_transition(obj, &to_pressed, LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(obj, theme_surface_pressed(), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_style_border_color(obj, theme_accent(), LV_STATE_PRESSED);
}

namespace {

// brand/homespeak.svg in TaskTask/homespeak, on its 64-unit grid: a rounded tile with a vertical gradient, a house
// (fill and a 3-unit round-joined stroke) and three level bars for its door.
int32_t u(int px, int v10) { return (px * v10 + 320) / 640; }  // v10: tenths of a grid unit

void mark_draw_cb(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target_obj(e);
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  const int px = lv_area_get_width(&a);
  const int ox = a.x1, oy = a.y1;
  const ThemeSpec& t = theme_spec();

  lv_draw_rect_dsc_t tile;
  lv_draw_rect_dsc_init(&tile);
  tile.radius = u(px, 140);
  tile.bg_color = lv_color_hex(t.brand_top);
  tile.bg_grad.dir = LV_GRAD_DIR_VER;
  tile.bg_grad.stops_count = 2;
  tile.bg_grad.stops[0].color = lv_color_hex(t.brand_top);
  tile.bg_grad.stops[0].opa = LV_OPA_COVER;
  tile.bg_grad.stops[0].frac = 0;
  tile.bg_grad.stops[1].color = lv_color_hex(t.brand_bottom);
  tile.bg_grad.stops[1].opa = LV_OPA_COVER;
  tile.bg_grad.stops[1].frac = 255;
  lv_draw_rect(layer, &tile, &a);

  const lv_color_t house = lv_color_hex(t.brand_house);
  // The walls, grown by half the stroke: x 13..51, y 27.5..55.5, corners 3 + 1.5.
  lv_draw_rect_dsc_t walls;
  lv_draw_rect_dsc_init(&walls);
  walls.radius = u(px, 45);
  walls.bg_color = house;
  lv_area_t w = {ox + u(px, 130), oy + u(px, 275), ox + u(px, 510) - 1, oy + u(px, 555) - 1};
  lv_draw_rect(layer, &walls, &w);

  // The roof: (9, 29) - (32, 9.5) - (55, 29), filled and stroked with round ends (the round join).
  lv_draw_triangle_dsc_t roof;
  lv_draw_triangle_dsc_init(&roof);
  roof.color = house;
  roof.p[0] = {ox + u(px, 90), oy + u(px, 290)};
  roof.p[1] = {ox + u(px, 320), oy + u(px, 95)};
  roof.p[2] = {ox + u(px, 550), oy + u(px, 290)};
  lv_draw_triangle(layer, &roof);
  lv_draw_line_dsc_t edge;
  lv_draw_line_dsc_init(&edge);
  edge.color = house;
  edge.width = std::max<int32_t>(1, u(px, 30));
  edge.round_start = edge.round_end = 1;
  const lv_point_precise_t pts[4] = {roof.p[0], roof.p[1], roof.p[2], roof.p[0]};
  for (int k = 0; k < 3; ++k) {
    edge.p1 = pts[k];
    edge.p2 = pts[k + 1];
    lv_draw_line(layer, &edge);
  }

  // The door: three level bars, x 21.5 / 29.5 / 37.5, 5 wide.
  lv_draw_rect_dsc_t bar;
  lv_draw_rect_dsc_init(&bar);
  bar.bg_color = lv_color_hex(t.brand_bars);
  bar.radius = LV_RADIUS_CIRCLE;
  const int bars[3][3] = {{215, 360, 100}, {295, 300, 220}, {375, 360, 100}};  // x, y, height (tenths)
  for (const auto& b : bars) {
    lv_area_t r = {ox + u(px, b[0]), oy + u(px, b[1]), ox + u(px, b[0] + 50) - 1, oy + u(px, b[1] + b[2]) - 1};
    lv_draw_rect(layer, &bar, &r);
  }
}

}  // namespace

lv_obj_t* ui_brand_mark(lv_obj_t* parent, int px) {
  lv_obj_t* o = ui_box(parent, 0, 0, px, px);
  lv_obj_add_event_cb(o, mark_draw_cb, LV_EVENT_DRAW_MAIN, nullptr);
  return o;
}
