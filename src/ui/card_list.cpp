// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// cardGrid and cardEntities, and the home page. Drawn at the screen's density (core/screen.h list_scale): the grid
// reflows to as many tiles as fit and the entities page goes two columns on a wide panel (core/layout.h); at the
// 4.3"'s comfortable density that is the 3 x 2 grid and the 4 rows it always had.
#include <algorithm>
#include <string>
#include <vector>

#include "core/clock_source.h"
#include "core/layout.h"
#include "core/protocol.h"
#include "ui/timer_screens.h"
#include "ui/ui_internal.h"

namespace ui {

namespace {

constexpr int kBodyY = kBodyTop;

// The scale the shown list page is drawn at (build_card_list sets it).
Scale g_sc;
int body_h() { return g_sc.h - kBodyTop - 4; }

bool drawable(const std::string& type) {
  static const char* kTypes[] = {"light", "switch", "fan", "shutter", "button", "text", "number", "input_sel", "timer"};
  for (const char* t : kTypes) {
    if (type == t) return true;
  }
  return false;  // "delete", unknown types (media_pl, ...): a blank slot
}

const char* popup_for(const std::string& type) {
  if (type == "light") return "popupLight";
  if (type == "shutter") return "popupShutter";
  return nullptr;
}

struct Ref {
  const char* entity;
  const char* type;
};

const Ref* ref(const Item& it) {
  auto* r = static_cast<Ref*>(lv_malloc(sizeof(Ref)));
  r->entity = keep(it.entity);
  r->type = keep(it.type);
  return r;
}

void free_ref_cb(lv_event_t* e) { lv_free(lv_event_get_user_data(e)); }

void attach(lv_obj_t* obj, const Ref* r, lv_event_cb_t cb, lv_event_code_t code) {
  lv_obj_add_event_cb(obj, cb, code, const_cast<Ref*>(r));
}

void open_detail(const Ref* r) {
  const char* page = popup_for(r->type);
  if (page == nullptr) return;
  state().open_detail(page, r->entity);
  send(ev_open_detail(page, r->entity));
}

void press_cb(lv_event_t* e) {
  const Ref* r = static_cast<const Ref*>(lv_event_get_user_data(e));
  send(ev_button(r->entity, "button"));
}

void long_press_cb(lv_event_t* e) {
  const Ref* r = static_cast<const Ref*>(lv_event_get_user_data(e));
  if (popup_for(r->type) == nullptr) return;
  lv_indev_t* indev = lv_indev_active();
  if (indev != nullptr) lv_indev_wait_release(indev);
  open_detail(r);
}

void detail_cb(lv_event_t* e) { open_detail(static_cast<const Ref*>(lv_event_get_user_data(e))); }

void toggle_cb(lv_event_t* e) {
  const Ref* r = static_cast<const Ref*>(lv_event_get_user_data(e));
  lv_obj_t* sw = lv_event_get_target_obj(e);
  send(ev_button(r->entity, "OnOff", lv_obj_has_state(sw, LV_STATE_CHECKED) ? "1" : "0"));
}

void action_cb(lv_event_t* e) {
  // user data is "<entity>\n<action>"
  const std::string s = static_cast<const char*>(lv_event_get_user_data(e));
  const size_t nl = s.find('\n');
  send(ev_button(s.substr(0, nl), s.substr(nl + 1)));
}

lv_color_t icon_color(const Item& it) { return rgb565_to_lv(it.color); }

// The item's icon; for one the add-on sent without an icon, or with one the font lacks, one for its type, so a
// tile never shows an empty chip. 0 when the add-on sent text in its place.
uint32_t item_icon(const Item& it) {
  if (ui_has_icon(it.icon)) return it.icon;
  if (it.icon == 0 && !it.icon_text.empty()) return 0;
  if (it.type == "light") return 0xF0335;    // lightbulb
  if (it.type == "switch") return 0xF0427;   // power-socket
  if (it.type == "fan") return 0xF0210;      // fan
  if (it.type == "shutter") return 0xF111C;  // window-shutter
  if (it.type == "button") return 0xF12A8;   // gesture-tap-button
  if (it.type == "timer") return 0xF051B;    // timer-outline
  return 0;
}

// ---- grid ----

// An entity that reads as on: a light, switch or fan whose value is 1. Its tile and chip take its icon colour.
bool lit(const Item& it) {
  return (it.type == "light" || it.type == "switch" || it.type == "fan") && it.value == "1";
}

// A tile filling the EU rect (x, y, w, h): the icon on a round chip over the name.
void build_tile_rect(lv_obj_t* scr, const Item& it, const Rect& t) {
  const Scale& sc = g_sc;
  lv_obj_t* b = make_button(scr, sc.x(t.x), sc.s(t.y), sc.s(t.w), sc.s(t.h), nullptr, nullptr);
  lv_obj_set_style_radius(b, sc.s(radius::kTile), 0);
  const Ref* r = ref(it);
  attach(b, r, press_cb, LV_EVENT_SHORT_CLICKED);
  attach(b, r, long_press_cb, LV_EVENT_LONG_PRESSED);
  attach(b, r, free_ref_cb, LV_EVENT_DELETE);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(b, sc.s(space::k2), 0);
  const bool on = lit(it);
  if (on) lv_obj_set_style_border_color(b, lv_color_mix(icon_color(it), theme_surface(), LV_OPA_40), 0);
  const int chip = std::min(sc.s(60), sc.s(t.h) - sc.s(40));
  if (item_icon(it) != 0) {
    icon_chip(b, chip, item_icon(it), icon_color(it), on);
  } else {
    lv_obj_t* c = icon_chip(b, chip, 0, icon_color(it), on);
    lv_obj_center(ui_label(c, ui_font_medium(sc.s(26)), icon_color(it), it.icon_text.c_str()));
  }
  lv_obj_t* n = ui_label(b, ui_font_medium(sc.s(type::kLabel)), on ? theme_text() : theme_text_dim(), it.name.c_str());
  lv_obj_set_size(n, sc.s(t.w - 12), lv_font_get_line_height(ui_font_medium(sc.s(type::kLabel))));
  lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
}

// A tile in the EU box (x, y, w, h), inset by a 5 px gap.
void build_tile_at(lv_obj_t* scr, const Item& it, int x, int y, int w, int h) {
  constexpr int pad = 5;
  build_tile_rect(scr, it, {x + pad, y + pad, w - 2 * pad, h - 2 * pad});
}

// The grid's body: under the dead band, 5 EU in from the canvas's sides.
Rect grid_area() { return {5, kBodyY, g_sc.w - 10, body_h()}; }

// ---- home ----
// A cardGrid with no prev/next buttons is the panel's only top-level card: the home page. Classic: with up to 4
// buttons it is drawn as a clock and date over one row of buttons, centred on the canvas. Split (the screen's home
// layout): the clock, the date and the sensors (text items) as chips on the left, the other buttons as tiles on the
// right. The clock text is the add-on's time~/date~ (or the firmware's SNTP fallback), as on the screensaver.

lv_obj_t* g_home_time = nullptr;
lv_obj_t* g_home_ampm = nullptr;  // AM/PM, small beside the clock; empty for a 24-hour clock
lv_obj_t* g_home_date = nullptr;
int g_home_date_max_w = 0;  // the split home's room for the date (0 on the classic home)
// The clock's right edge may not pass this x: the voice sleep-sound tile sits top right, and a
// centred "10:58 PM" would run under it. The full width when nothing is there.
int g_home_clock_limit = kDisplayWidth;
// Where the clock pair is centred (panel px) and its top: the panel's middle on the classic home, the left pane's
// on the split one.
int g_home_clock_cx = kDisplayWidth / 2;
int g_home_clock_y = 0;
int g_home_clock_left = 0;  // the clock pair's left edge may not pass this (the split pane's)
Scale g_home_sc;

constexpr size_t kHomeMaxTiles = 4;
// The split home: up to this many sensor chips on the left and tiles on the right.
constexpr size_t kSplitMaxChips = 4;
constexpr size_t kSplitMaxTiles = 6;

// The labels die with their screen whatever page replaces it, so they clear their own pointer.
// rebuild() builds the next screen before deleting the old one: a home-to-home rebuild has
// already pointed it at the new label, which must survive the old label's deletion.
void clear_on_delete_cb(lv_event_t* e) {
  auto** slot = static_cast<lv_obj_t**>(lv_event_get_user_data(e));
  if (*slot == lv_event_get_target_obj(e)) *slot = nullptr;
}

// The header chip band (timers, alerts) in the home's EU, rounded up; 0 when it is empty.
int band_eu() {
  const int px = timer_ui_band_px();
  return px == 0 ? 0 : (px * g_home_sc.den + g_home_sc.num - 1) / g_home_sc.num;
}

bool split_home() { return state().home_layout() == HomeLayout::Split; }
// A sensor on the split home: a text item (a grid sensor's value) goes in a chip, not a tile.
bool is_chip(const Item& it) { return split_home() && it.type == "text"; }

bool is_home(const std::string& page, const CardList& l) {
  if (page != "cardGrid" || !l.prev.entity.empty() || !l.next.entity.empty()) return false;
  size_t tiles = 0, chips = 0;
  for (const auto& it : l.items) {
    if (!drawable(it.type)) continue;
    if (is_chip(it)) {
      ++chips;
    } else {
      ++tiles;
    }
  }
  if (split_home()) return tiles + chips > 0 && tiles <= kSplitMaxTiles && chips <= kSplitMaxChips;
  return tiles > 0 && tiles <= kHomeMaxTiles;
}

// Places the clock: the time and its AM/PM centred as a pair on g_home_clock_cx, moved left only as far as it takes
// to clear g_home_clock_limit (and never past g_home_clock_left).
void layout_home_clock() {
  const Scale& sc = g_home_sc;
  lv_obj_update_layout(g_home_time);
  lv_obj_update_layout(g_home_ampm);
  const int time_w = lv_obj_get_width(g_home_time);
  const int ampm_w = lv_obj_get_width(g_home_ampm);
  const int gap = ampm_w == 0 ? 0 : sc.s(8);
  const int pair_w = time_w + gap + ampm_w;
  int shift = (ampm_w + gap) / 2;
  const int right = g_home_clock_cx + pair_w / 2;
  const int room = g_home_clock_cx - g_home_clock_left - (pair_w + 1) / 2;
  if (right > g_home_clock_limit) shift += std::max(0, std::min(right - g_home_clock_limit, room));
  lv_obj_set_pos(g_home_time, g_home_clock_cx - time_w / 2 - shift, g_home_clock_y);
  lv_obj_align_to(g_home_ampm, g_home_time, LV_ALIGN_OUT_RIGHT_BOTTOM, gap, -sc.s(18));
}

// Sets the clock text; "1:08 PM" shows "1:08" large with "PM" small at its baseline.
void set_home_time(const std::string& time) {
  std::string main, ampm;
  split_ampm(time, &main, &ampm);
  lv_label_set_text(g_home_time, main.c_str());
  lv_label_set_text(g_home_ampm, ampm.c_str());
  layout_home_clock();
}

// The clock, its AM/PM and the date; `clock_px` is the clock's font size.
void make_home_clock(lv_obj_t* scr, int clock_px) {
  const Scale& sc = g_home_sc;
  const Screensaver& s = state().screensaver();
  g_home_time = ui_label(scr, ui_font(clock_px), theme_text(), "");
  g_home_ampm = ui_label(scr, ui_font_medium(sc.s(26)), theme_text_dim(), "");
  g_home_clock_limit = kDisplayWidth;
  g_home_date = ui_label(scr, ui_font(sc.s(24)), theme_accent(), s.date.c_str());
  lv_obj_add_event_cb(g_home_time, clear_on_delete_cb, LV_EVENT_DELETE, &g_home_time);
  lv_obj_add_event_cb(g_home_ampm, clear_on_delete_cb, LV_EVENT_DELETE, &g_home_ampm);
  lv_obj_add_event_cb(g_home_date, clear_on_delete_cb, LV_EVENT_DELETE, &g_home_date);
}

void build_home_classic(lv_obj_t* scr, const CardList& l) {
  const Scale& sc = g_home_sc;
  // The 480 x 320 home, centred on the canvas (the 4.3"'s comfortable canvas is exactly that). With timer or alert
  // chips in the header band it starts below the band, and the tiles give up what that takes from the bottom.
  const int ox = (sc.w - kEuWidth) / 2, oy = std::max((sc.h - kEuHeight) / 2, band_eu());
  const int cut = std::max(0, oy + kEuHeight - sc.h);
  g_home_clock_cx = kDisplayWidth / 2;
  g_home_clock_left = 0;
  g_home_clock_y = sc.s(oy + 6);
  make_home_clock(scr, sc.s(type::kDisplay));
  set_home_time(state().screensaver().time);
  lv_obj_align(g_home_date, LV_ALIGN_TOP_MID, 0, sc.s(oy + 132 - cut / 2));
  voice_home_hooks(scr, g_home_time, sc, {ox + 372, oy + 20, 100, 104});

  std::vector<const Item*> tiles;
  for (const auto& it : l.items) {
    if (drawable(it.type) && tiles.size() < kHomeMaxTiles) tiles.push_back(&it);
  }
  const int top = oy + 184 - cut / 2, h = kEuHeight - 184 - 4 - cut / 2 - (cut - cut / 2);
  const int w = kEuWidth / static_cast<int>(tiles.size());
  for (size_t k = 0; k < tiles.size(); ++k) build_tile_at(scr, *tiles[k], ox + static_cast<int>(k) * w, top, w, h);
}

// A sensor chip on the split home: its icon (or nothing), its name, and its value at the right.
void build_chip(lv_obj_t* scr, const Item& it, const Rect& r) {
  const Scale& sc = g_home_sc;
  lv_obj_t* c = ui_box(scr, sc.x(r.x), sc.s(r.y), sc.s(r.w), sc.s(r.h));
  lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(c, theme_surface(), 0);
  lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
  const Ref* rf = ref(it);
  attach(c, rf, free_ref_cb, LV_EVENT_DELETE);
  const int pad = sc.s(14);
  int name_x = pad;
  if (it.icon != 0 && ui_has_icon(it.icon)) {
    lv_obj_t* i = ui_icon(c, sc.s(22), it.icon, icon_color(it));
    lv_obj_align(i, LV_ALIGN_LEFT_MID, pad, 0);
    name_x = pad + sc.s(30);
  }
  const std::string& value = it.value.empty() ? it.icon_text : it.value;
  lv_obj_t* v = ui_label(c, ui_font_medium(sc.s(type::kBody)), theme_text(), value.c_str());
  lv_obj_align(v, LV_ALIGN_RIGHT_MID, -pad, 0);
  lv_obj_update_layout(v);
  lv_obj_t* n = ui_label(c, ui_font(sc.s(type::kLabel)), theme_text_dim(), it.name.c_str());
  lv_obj_set_width(n, std::max(0, sc.s(r.w) - name_x - pad - static_cast<int>(lv_obj_get_width(v)) - sc.s(8)));
  lv_obj_set_height(n, lv_font_get_line_height(ui_font(sc.s(type::kLabel))));
  lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_align(n, LV_ALIGN_LEFT_MID, name_x, 0);
}

// Sets the split home's date font: the classic size, or smaller when a long date would not fit the pane.
// Returns the font size used.
int fit_home_date() {
  const Scale& sc = g_home_sc;
  int px = sc.s(24);
  for (int eu : {24, 20, 18, 16}) {
    px = sc.s(eu);
    lv_obj_set_style_text_font(g_home_date, ui_font(px), 0);
    lv_obj_update_layout(g_home_date);
    if (lv_obj_get_width(g_home_date) <= g_home_date_max_w) break;
  }
  return px;
}

void build_home_split(lv_obj_t* scr, const CardList& l) {
  const Scale& sc = g_home_sc;
  std::vector<const Item*> tiles, chips;
  for (const auto& it : l.items) {
    if (!drawable(it.type)) continue;
    if (is_chip(it)) {
      if (chips.size() < kSplitMaxChips) chips.push_back(&it);
    } else if (tiles.size() < kSplitMaxTiles) {
      tiles.push_back(&it);
    }
  }
  // The left pane: two fifths of the canvas, at least 240 EU so a chip holds its name and value (all of it with no
  // tiles).
  const int pane_w = tiles.empty() ? sc.w : std::max(sc.w * 2 / 5, 240);
  // The clock's size: as big as the pane takes, at most the classic home's.
  int clock_px = std::min(sc.s(type::kDisplay), sc.s((pane_w - 56) * 2 / 5));
  g_home_clock_cx = sc.x(pane_w / 2);
  g_home_clock_left = sc.x(8);
  g_home_clock_y = 0;
  make_home_clock(scr, clock_px);
  set_home_time(state().screensaver().time);
  lv_obj_update_layout(g_home_time);
  const int clock_h = lv_font_get_line_height(ui_font(clock_px));
  g_home_date_max_w = sc.s(pane_w - 16);
  const int date_px = fit_home_date();
  const int date_h = lv_font_get_line_height(ui_font(date_px));
  // Chips under the date, 44 EU each with 10 between; the clock, date and chips centred in the pane's height. Below a
  // header chip band they close up (down to 34 EU each) to keep to the panel.
  const int band = timer_ui_band_px();
  const int nchips = static_cast<int>(chips.size());
  int chip_h = 44, chip_gap = 10, date_gap = 24;
  auto chips_eu = [&] { return nchips == 0 ? 0 : date_gap + nchips * (chip_h + chip_gap) - chip_gap; };
  const int room_px = sc.s(sc.h) - band - sc.s(8);
  if (band > 0 && nchips > 0 && clock_h + date_h + sc.s(chips_eu()) > room_px) {
    date_gap = 12;
    chip_gap = 6;
    const int over_eu = (clock_h + date_h + sc.s(chips_eu()) - room_px) * sc.den / sc.num + 1;
    chip_h = std::max(34, chip_h - (over_eu + nchips - 1) / nchips);
  }
  const int block_px = clock_h + date_h + sc.s(chips_eu());
  const int top_px = band + std::max(band > 0 ? 0 : sc.s(8), (sc.s(sc.h) - band - block_px) / 2);
  g_home_clock_y = top_px;
  layout_home_clock();
  lv_obj_align(g_home_date, LV_ALIGN_TOP_MID, g_home_clock_cx - kDisplayWidth / 2, top_px + clock_h);
  int chip_y_px = top_px + clock_h + date_h + sc.s(date_gap);
  for (const Item* c : chips) {
    build_chip(scr, *c, {16, chip_y_px * sc.den / sc.num, pane_w - 32, chip_h});
    chip_y_px += sc.s(chip_h + chip_gap);
  }
  voice_home_hooks(scr, g_home_time, sc, {8, sc.h - 112, 100, 104});
  if (tiles.empty()) return;

  // The right pane: the tiles in 1 to 3 columns, filling it.
  const int top = std::max(10, band_eu());
  const Rect area{pane_w + 5, top, sc.w - pane_w - 10, sc.h - 10 - top};
  const int n = static_cast<int>(tiles.size());
  const GridPlan most = grid_plan(area.w, area.h);
  const int cols = std::min(most.cols, n <= 2 ? n : (n <= 4 ? 2 : 3));
  const int rows = (n + cols - 1) / cols;
  for (int k = 0; k < n; ++k) {
    build_tile_rect(scr, *tiles[k], grid_tile(area, cols, rows, k % cols, k / cols, kGridGap));
  }
}

void build_home(lv_obj_t* scr, const CardList& l) {
  g_home_sc = g_sc;
  g_home_date_max_w = 0;
  if (split_home()) {
    build_home_split(scr, l);
  } else {
    build_home_classic(scr, l);
  }
}

void build_grid(lv_obj_t* scr, const CardList& l) {
  const Rect area = grid_area();
  const GridPlan g = grid_plan(area.w, area.h);
  const size_t capacity = static_cast<size_t>(g.cols * g.rows);
  size_t slot = 0;
  for (const auto& it : l.items) {
    if (slot >= capacity) break;
    if (drawable(it.type)) {
      const int col = static_cast<int>(slot) % g.cols, row = static_cast<int>(slot) / g.cols;
      build_tile_rect(scr, it, grid_tile(area, g.cols, g.rows, col, row, kGridGap));
    }
    ++slot;
  }
}

// ---- entities ----

lv_obj_t* small_button(lv_obj_t* parent, int x, int y, int w, int h, const std::string& entity,
                       const char* action) {
  lv_obj_t* b = make_button(parent, x, y, w, h, action_cb, keep(entity + "\n" + action));
  lv_obj_set_style_radius(b, g_sc.s(radius::kButton), 0);
  return b;
}

// A shutter item's value: up|stop|down icons, then enable/disable for each. Empty if malformed.
std::vector<std::string> shutter_fields(const Item& it) {
  std::vector<std::string> f;
  size_t start = 0;
  while (true) {
    const size_t bar = it.value.find('|', start);
    f.push_back(it.value.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
    if (bar == std::string::npos) break;
    start = bar + 1;
  }
  if (f.size() < 6) f.clear();
  return f;
}

// One up/stop/down button; (x, y, w, h) in panel pixels relative to `parent`.
void cover_button(lv_obj_t* parent, const Item& it, const std::vector<std::string>& f, int k, int x, int y, int w,
                  int h, int icon_px) {
  static const char* kActions[3] = {"up", "stop", "down"};
  const uint32_t icon = parse_glyph(f[k]).mdi;
  if (icon == 0) return;
  const bool enabled = f[3 + k] == "enable";
  lv_obj_t* b = small_button(parent, x, y, w, h, it.entity, kActions[k]);
  lv_obj_t* i = ui_icon(b, icon_px, icon, enabled ? theme_text() : theme_text_faint());
  lv_obj_center(i);
  if (!enabled) set_button_disabled(b);
}

void build_shutter_controls(lv_obj_t* row, const Item& it, const CoverRow& layout) {
  const std::vector<std::string> f = shutter_fields(it);
  if (f.empty()) return;
  const int icon_px = layout.button[0].h >= 80 ? g_sc.s(40) : g_sc.s(32);
  for (int k = 0; k < 3; ++k) {
    const Rect& r = layout.button[k];
    cover_button(row, it, f, k, g_sc.s(r.x), g_sc.s(r.y), g_sc.s(r.w), g_sc.s(r.h), icon_px);
  }
}

// Row `index` of column `col` (EU row height rh, column width row_w from the page's EntityPlan).
void build_row(lv_obj_t* scr, const Item& it, int col, int index, int rh, int row_w) {
  const int row_h = g_sc.s(rh);
  const int row_x = 10 + col * (row_w + kColumnGap);
  lv_obj_t* row = ui_box(scr, g_sc.x(row_x), g_sc.s(kBodyY + index * rh), g_sc.s(row_w), row_h);
  const Ref* r = ref(it);
  attach(row, r, free_ref_cb, LV_EVENT_DELETE);
  const CoverRow cover = cover_row(row_w, rh);
  const bool shutter = it.type == "shutter";
  // The name's room: on the 4.3"'s 460 EU row, 270 for the icon and name and 216 for the name.
  const int label_w = row_w - 190;

  // Icon and name; for lights and shades they open the detail popup.
  lv_obj_t* label_area = ui_box(row, 0, 0, g_sc.s(shutter ? cover.label_w : label_w), row_h);
  if (popup_for(it.type) != nullptr) {
    lv_obj_add_flag(label_area, LV_OBJ_FLAG_CLICKABLE);
    attach(label_area, r, detail_cb, LV_EVENT_SHORT_CLICKED);
  }
  lv_obj_t* icon = icon_chip(label_area, g_sc.s(38), item_icon(it), icon_color(it), lit(it));
  lv_obj_align(icon, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t* name = ui_label(label_area, ui_font(g_sc.s(type::kBody)), theme_text(), it.name.c_str());
  lv_obj_set_width(name, g_sc.s(shutter ? cover.label_w - 50 : label_w - 54));
  lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, g_sc.s(50), 0);

  const int right = g_sc.s(row_w);
  if (it.type == "light" || it.type == "switch" || it.type == "fan") {
    lv_obj_t* sw = lv_switch_create(row);
    lv_obj_set_size(sw, g_sc.s(62), g_sc.s(32));
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -g_sc.s(4), 0);
    lv_obj_set_style_bg_color(sw, theme_line(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, theme_accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, theme_text_dim(), LV_PART_KNOB);
    lv_obj_set_style_bg_color(sw, theme_on_accent(), LV_PART_KNOB | LV_STATE_CHECKED);
    lv_obj_set_style_pad_all(sw, -g_sc.s(3), LV_PART_KNOB);
    if (it.value == "1") lv_obj_add_state(sw, LV_STATE_CHECKED);
    attach(sw, r, toggle_cb, LV_EVENT_VALUE_CHANGED);
  } else if (it.type == "shutter") {
    build_shutter_controls(row, it, cover);
  } else if (it.type == "button" || it.type == "input_sel") {
    lv_obj_t* b = small_button(row, right - g_sc.s(110), (row_h - g_sc.s(40)) / 2, g_sc.s(110), g_sc.s(40), it.entity, "button");
    lv_obj_t* t = ui_label(b, ui_font_medium(g_sc.s(17)), theme_accent(), it.value.c_str());
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_center(t);
  } else if (it.type == "text" || it.type == "number" || it.type == "timer") {
    std::string v = it.value;
    if (it.type == "number") v = v.substr(0, v.find('|'));
    lv_obj_t* t = ui_label(row, ui_font(g_sc.s(20)), theme_text(), v.c_str());
    lv_obj_align(t, LV_ALIGN_RIGHT_MID, -g_sc.s(4), 0);
  }
}

// A page of 1..kMaxCoverColumns covers and nothing else: one column per cover, its icon and
// name on top (tap: the shutter popup), then up / stop / down stacked to the bottom.
void build_cover_columns(lv_obj_t* scr, const std::vector<const Item*>& covers) {
  const Rect area{10, kBodyY, g_sc.w - 20, body_h()};
  for (size_t k = 0; k < covers.size(); ++k) {
    const Item& it = *covers[k];
    const CoverColumn c = cover_column(area, covers.size(), k);
    const Ref* r = ref(it);
    lv_obj_t* head = ui_box(scr, g_sc.x(c.header.x), g_sc.s(c.header.y), g_sc.s(c.header.w), g_sc.s(c.header.h));
    attach(head, r, free_ref_cb, LV_EVENT_DELETE);
    lv_obj_add_flag(head, LV_OBJ_FLAG_CLICKABLE);
    attach(head, r, detail_cb, LV_EVENT_SHORT_CLICKED);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, g_sc.s(8), 0);
    if (it.icon != 0) ui_icon(head, g_sc.s(28), it.icon, icon_color(it));
    lv_obj_t* name = ui_label(head, ui_font_medium(g_sc.s(22)), theme_text(), it.name.c_str());
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_max_width(name, g_sc.s(c.header.w - 40), 0);

    const std::vector<std::string> f = shutter_fields(it);
    if (f.empty()) continue;
    for (int b = 0; b < 3; ++b) {
      const Rect& br = c.button[b];
      cover_button(scr, it, f, b, g_sc.x(br.x), g_sc.s(br.y), g_sc.s(br.w), g_sc.s(br.h), b == 1 ? g_sc.s(40) : g_sc.s(56));
    }
  }
}

void build_entities(lv_obj_t* scr, const CardList& l) {
  const int area_w = g_sc.w - 20;
  // Drawn slots, capped at what the page holds: the 4 rows the add-on sends on the 4.3", more (in two columns) on a
  // bigger canvas.
  const EntityPlan most = entity_plan(area_w, body_h(), 1000, false);
  const size_t capacity = static_cast<size_t>(most.cols * most.rows);
  std::vector<const Item*> slots;
  for (const auto& it : l.items) {
    if (slots.size() >= capacity) break;
    slots.push_back(&it);
  }
  std::vector<const Item*> covers;
  bool other = false;
  for (const Item* it : slots) {
    if (it->type == "shutter") {
      covers.push_back(it);
    } else if (drawable(it->type)) {
      other = true;
    }
  }
  if (!other && !covers.empty() && covers.size() <= kMaxCoverColumns) {
    build_cover_columns(scr, covers);
    return;
  }
  // Rows of the fixed height; a page with covers lets them grow into free height so the cover buttons are bigger.
  // In one column a page without covers keeps at least four rows' places whatever it holds (the 4.3"'s page).
  const size_t one_column = std::max<size_t>(4, slots.size());
  const EntityPlan e = entity_plan(area_w, body_h(), covers.empty() && most.cols == 1 ? one_column : slots.size(),
                                   !covers.empty());
  int index = 0;
  for (const Item* it : slots) {
    if (drawable(it->type)) build_row(scr, *it, index / e.rows, index % e.rows, e.row_h, e.col_w);
    ++index;
  }
}

}  // namespace

void build_card_list(lv_obj_t* scr) {
  const CardList& l = state().list();
  g_home_time = g_home_ampm = g_home_date = nullptr;
  g_sc = list_scale(state().density());
  if (is_home(state().page(), l)) {
    build_home(scr, l);
    return;
  }
  build_title_bar(scr, l.title, l.prev, l.next, g_sc);
  if (state().page() == "cardEntities") {
    build_entities(scr, l);
  } else {
    build_grid(scr, l);
  }
}

bool home_shown() { return g_home_time != nullptr; }

void home_clock_keep_left_of(int x) {
  g_home_clock_limit = x;
  if (g_home_time != nullptr && g_home_ampm != nullptr) layout_home_clock();
}

void update_home_clock() {
  const Screensaver& s = state().screensaver();
  if (g_home_time != nullptr && g_home_ampm != nullptr) set_home_time(s.time);
  if (g_home_date != nullptr) {
    lv_label_set_text(g_home_date, s.date.c_str());
    if (g_home_date_max_w > 0) fit_home_date();
  }
}

}  // namespace ui
