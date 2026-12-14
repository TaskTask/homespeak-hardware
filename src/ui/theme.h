#pragma once
// Layout and fonts. Pages are laid out on the NSPanel EU grid (480x320), scaled to the panel's
// height and centred (core/screen.h: S(), X(), kSideMargin per board).
#include <lvgl.h>

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/screen.h"

lv_color_t rgb565_to_lv(uint16_t c);

// Fonts from TTFs in flash, one instance per pixel size, created on first use.
const lv_font_t* ui_font(int px);         // Roboto Regular
const lv_font_t* ui_font_medium(int px);  // Roboto Medium
const lv_font_t* ui_icon_font(int px);    // Material Design Icons

#if defined(NS_FONTS_EXTERNAL)
// Builds without embedded TTFs (the browser build, tools/web) are given them before the UI starts.
// The data must stay alive for the program's lifetime.
enum class FontFace { Regular = 0, Medium = 1, Icons = 2 };
void theme_set_font_data(FontFace face, const uint8_t* data, size_t size);
#endif

// UTF-8 for one code point (for icon labels).
std::string utf8_encode(uint32_t cp);

// Panel background (the add-on's dimmode background colour).
void theme_set_background(uint16_t rgb565);
lv_color_t theme_bg();
lv_color_t theme_surface();  // slightly lighter than the background, for tiles and buttons
lv_color_t theme_text();
lv_color_t theme_text_dim();
lv_color_t theme_accent();

// A label using `font`, coloured `color`, with no background.
lv_obj_t* ui_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text);
// An MDI icon label; an empty label if `mdi` is 0.
lv_obj_t* ui_icon(lv_obj_t* parent, int px, uint32_t mdi, lv_color_t color);
// A plain container with no padding, border, background or scrolling.
lv_obj_t* ui_box(lv_obj_t* parent, int x, int y, int w, int h);

// MDI code points used by the firmware's own chrome (not sent by the add-on).
namespace mdi {
constexpr uint32_t kMinus = 0xF0374;
constexpr uint32_t kPlus = 0xF0415;
constexpr uint32_t kClose = 0xF0156;
constexpr uint32_t kChevronLeft = 0xF0141;
constexpr uint32_t kPower = 0xF0425;
constexpr uint32_t kLanDisconnect = 0xF0319;
constexpr uint32_t kCloudOff = 0xF0164;
constexpr uint32_t kPalette = 0xF03D8;
constexpr uint32_t kBrightness = 0xF00DF;
constexpr uint32_t kThermometer = 0xF050F;
constexpr uint32_t kAlert = 0xF0026;
constexpr uint32_t kDotsHorizontal = 0xF01D8;
}  // namespace mdi
