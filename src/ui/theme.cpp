#include "ui/theme.h"

#include <map>

#if defined(NS_FONTS_EXTERNAL)
// The browser build (tools/web): the page hands the TTFs over before the UI starts.
namespace {
const uint8_t* g_font_start[3] = {nullptr, nullptr, nullptr};
const uint8_t* g_font_end[3] = {nullptr, nullptr, nullptr};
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
#endif

namespace {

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

uint8_t lighten(uint8_t v, int by) { return static_cast<uint8_t>(v + by > 255 ? 255 : v + by); }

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
lv_color_t theme_bg() { return g_bg; }
lv_color_t theme_surface() {
  return lv_color_make(lighten(g_bg.red, 18), lighten(g_bg.green, 18), lighten(g_bg.blue, 18));
}
lv_color_t theme_text() { return lv_color_white(); }
lv_color_t theme_text_dim() { return lv_color_make(0xA8, 0xA8, 0xA8); }
lv_color_t theme_accent() { return lv_color_make(0x03, 0xA9, 0xF4); }

lv_obj_t* ui_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text ? text : "");
  return l;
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
