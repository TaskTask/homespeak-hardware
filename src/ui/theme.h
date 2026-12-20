// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The design system: colour, type, spacing, radius and motion tokens, the fonts, and the Homespeak mark.
// Every page and every board draws with these, so a look is changed here and nowhere else (docs/design-system.md).
// Pages are laid out on the NSPanel EU grid (480x320), scaled to the panel's height and centred (core/screen.h:
// S(), X(), kSideMargin per board); the sizes below are EU px unless they say otherwise.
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
// The "Homespeak" wordmark (Nunito ExtraBold, only its letters: assets/brand_wordmark.ttf). Roboto Medium where
// the build has no wordmark font (a browser build not given it).
const lv_font_t* ui_font_brand(int px);

#if defined(NS_FONTS_EXTERNAL)
// Builds without embedded TTFs (the browser build, tools/web) are given them before the UI starts.
// The data must stay alive for the program's lifetime.
enum class FontFace { Regular = 0, Medium = 1, Icons = 2, Brand = 3 };
void theme_set_font_data(FontFace face, const uint8_t* data, size_t size);
#endif

// UTF-8 for one code point (for icon labels).
std::string utf8_encode(uint32_t cp);

// ---- Type scale (EU px; S() scales them) ----
namespace type {
constexpr int kDisplay = 96;   // the clocks
constexpr int kHero = 72;      // the thermostat setpoint
constexpr int kHeadline = 30;  // a recipe or notification heading
constexpr int kTitle = 22;     // title bars, button labels
constexpr int kBody = 20;      // entity names, values
constexpr int kLabel = 18;     // tile names, secondary text
constexpr int kCaption = 16;   // captions over values ("Mode")
constexpr int kMicro = 14;     // the smallest print
}  // namespace type

// ---- Spacing and radii (EU px) ----
namespace space {
constexpr int k1 = 4, k2 = 8, k3 = 12, k4 = 16, k6 = 24;
}  // namespace space
namespace radius {
constexpr int kTile = 14;    // grid tiles, cards
constexpr int kButton = 12;  // buttons
constexpr int kChip = 10;    // small chips and inner cards
}  // namespace radius

// ---- Motion ----
constexpr uint32_t kPressMs = 90;     // a pressed tile's colour change
constexpr uint32_t kReleaseMs = 160;  // and back

// ---- Colour ----
// A theme sets the colours; the page background stays the add-on's dimmode background, and the surfaces are mixed
// from it, so every background the add-on offers still reads. "homespeak" (the default) is the brand's: amber
// accent (warm, kind at night), cool teal-tinted surfaces. "classic" is the earlier look: Home Assistant blue on
// neutral grey. Homespeak can pick one by name (theme_select); nothing in protocol 1.0 sends it yet.
struct ThemeSpec {
  const char* id;
  uint32_t accent, on_accent;              // the accent and text drawn on it
  uint32_t text, text_dim, text_faint;     // primary, secondary, tertiary text
  uint32_t tint;                           // mixed into the background for surfaces
  uint8_t surface_mix, pressed_mix, line_mix;  // how much tint (0..255): surface, pressed surface, hairline
  uint32_t ok, warn, serious, bad;         // status levels
  uint32_t brand_top, brand_bottom, brand_house, brand_bars;  // the Homespeak mark
  uint32_t boot_bg;                        // the boot and setup screens' background (before the add-on's)
};
bool theme_select(const char* id);  // false (and no change) for an unknown id
const ThemeSpec& theme_spec();

// Panel background (the add-on's dimmode background colour).
void theme_set_background(uint16_t rgb565);
lv_color_t theme_bg();
lv_color_t theme_surface();          // tiles, buttons and cards: the background with the theme's tint
lv_color_t theme_surface_pressed();  // a surface under a finger
lv_color_t theme_line();             // hairlines and tracks
lv_color_t theme_text();
lv_color_t theme_text_dim();
lv_color_t theme_text_faint();       // disabled controls, axis labels
lv_color_t theme_accent();
lv_color_t theme_on_accent();
lv_color_t theme_ok();
lv_color_t theme_warn();
lv_color_t theme_serious();
lv_color_t theme_bad();
lv_color_t theme_boot_bg();
lv_color_t theme_boot_surface();  // a surface and a hairline on the boot background
lv_color_t theme_boot_line();
lv_color_t theme_hex(uint32_t rgb);

// A label using `font`, coloured `color`, with no background.
lv_obj_t* ui_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text);
// Whether the icon font (a 4 MB board's subset, or an icon newer than the font) has this icon.
bool ui_has_icon(uint32_t mdi);
// An MDI icon label; an empty label if `mdi` is 0.
lv_obj_t* ui_icon(lv_obj_t* parent, int px, uint32_t mdi, lv_color_t color);
// A plain container with no padding, border, background or scrolling.
lv_obj_t* ui_box(lv_obj_t* parent, int x, int y, int w, int h);
// A surface: a box with the surface colour, a hairline edge and `radius_px` corners.
lv_obj_t* ui_surface(lv_obj_t* parent, int x, int y, int w, int h, int radius_px);
// Gives a clickable object the pressed look: the pressed surface, eased in and out (kPressMs, kReleaseMs).
void ui_pressable(lv_obj_t* obj);
// The Homespeak mark (a house whose door is a voice), `px` square, drawn as shapes: no image in flash or RAM.
lv_obj_t* ui_brand_mark(lv_obj_t* parent, int px);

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
// The boot and setup screens' stages.
constexpr uint32_t kWifi = 0xF05A9;
constexpr uint32_t kServer = 0xF048B;
constexpr uint32_t kHomeAssistant = 0xF07D0;
constexpr uint32_t kMicrophone = 0xF036C;
constexpr uint32_t kCheck = 0xF0E1E;  // check-bold
constexpr uint32_t kWifiOff = 0xF05AA;
constexpr uint32_t kAlertCircle = 0xF05D6;  // alert-circle-outline
constexpr uint32_t kQrcode = 0xF0432;
constexpr uint32_t kWeb = 0xF059F;
}  // namespace mdi
