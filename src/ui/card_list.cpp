// cardGrid (3x2 tiles) and cardEntities (4 rows).
#include <algorithm>
#include <string>
#include <vector>

#include "core/clock_source.h"
#include "core/layout.h"
#include "core/protocol.h"
#include "ui/ui_internal.h"

namespace ui {

namespace {

constexpr int kBodyY = kBodyTop;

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
  lv_obj_t* b = make_button(scr, X(t.x), S(t.y), S(t.w), S(t.h), nullptr, nullptr);
  lv_obj_set_style_radius(b, S(radius::kTile), 0);
  const Ref* r = ref(it);
  attach(b, r, press_cb, LV_EVENT_SHORT_CLICKED);
  attach(b, r, long_press_cb, LV_EVENT_LONG_PRESSED);
  attach(b, r, free_ref_cb, LV_EVENT_DELETE);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(b, S(space::k2), 0);
  const bool on = lit(it);
  if (on) lv_obj_set_style_border_color(b, lv_color_mix(icon_color(it), theme_surface(), LV_OPA_40), 0);
  const int chip = std::min(S(60), S(t.h) - S(40));
  if (item_icon(it) != 0) {
    icon_chip(b, chip, item_icon(it), icon_color(it), on);
  } else {
    lv_obj_t* c = icon_chip(b, chip, 0, icon_color(it), on);
    lv_obj_center(ui_label(c, ui_font_medium(S(26)), icon_color(it), it.icon_text.c_str()));
  }
  lv_obj_t* n = ui_label(b, ui_font_medium(S(type::kLabel)), on ? theme_text() : theme_text_dim(), it.name.c_str());
  lv_obj_set_size(n, S(t.w - 12), lv_font_get_line_height(ui_font_medium(S(type::kLabel))));
  lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
}

// A tile in the EU box (x, y, w, h), inset by a 5 px gap.
void build_tile_at(lv_obj_t* scr, const Item& it, int x, int y, int w, int h) {
  constexpr int pad = 5;
  build_tile_rect(scr, it, {x + pad, y + pad, w - 2 * pad, h - 2 * pad});
}

// The grid's 3 x 2 tiles: the top row's tops sit on the body's top edge, under the dead band.
void build_tile(lv_obj_t* scr, const Item& it, int col, int row) {
  build_tile_rect(scr, it, grid_tile({5, kBodyY, kEuWidth - 10, kBodyH}, 3, 2, col, row));
}

// ---- home ----
// A cardGrid with no prev/next buttons is the panel's only top-level card: the home page.
// With up to 4 buttons it is drawn as a clock and date over one row of buttons. The clock
// text is the add-on's time~/date~ (or the firmware's SNTP fallback), as on the screensaver.

lv_obj_t* g_home_time = nullptr;
lv_obj_t* g_home_ampm = nullptr;  // AM/PM, small beside the clock; empty for a 24-hour clock
lv_obj_t* g_home_date = nullptr;
// The clock's right edge may not pass this x: the voice sleep-sound tile sits top right, and a
// centred "10:58 PM" would run under it. The full width when nothing is there.
int g_home_clock_limit = kDisplayWidth;

constexpr size_t kHomeMaxTiles = 4;

// The labels die with their screen whatever page replaces it, so they clear their own pointer.
// rebuild() builds the next screen before deleting the old one: a home-to-home rebuild has
// already pointed it at the new label, which must survive the old label's deletion.
void clear_on_delete_cb(lv_event_t* e) {
  auto** slot = static_cast<lv_obj_t**>(lv_event_get_user_data(e));
  if (*slot == lv_event_get_target_obj(e)) *slot = nullptr;
}

bool is_home(const std::string& page, const CardList& l) {
  if (page != "cardGrid" || !l.prev.entity.empty() || !l.next.entity.empty()) return false;
  size_t n = 0;
  for (const auto& it : l.items) {
    if (drawable(it.type)) ++n;
  }
  return n > 0 && n <= kHomeMaxTiles;
}

// Places the clock: the time and its AM/PM centred as a pair, moved left only as far as it takes
// to clear g_home_clock_limit.
void layout_home_clock() {
  lv_obj_update_layout(g_home_time);
  lv_obj_update_layout(g_home_ampm);
  const int ampm_w = lv_obj_get_width(g_home_ampm);
  const int gap = ampm_w == 0 ? 0 : S(8);
  const int pair_w = lv_obj_get_width(g_home_time) + gap + ampm_w;
  int shift = (ampm_w + gap) / 2;
  const int right = (kDisplayWidth + pair_w) / 2;
  if (right > g_home_clock_limit) shift += std::min(right - g_home_clock_limit, (kDisplayWidth - pair_w) / 2);
  lv_obj_align(g_home_time, LV_ALIGN_TOP_MID, -shift, S(6));
  lv_obj_align_to(g_home_ampm, g_home_time, LV_ALIGN_OUT_RIGHT_BOTTOM, gap, -S(18));
}

// Sets the clock text; "1:08 PM" shows "1:08" large with "PM" small at its baseline.
void set_home_time(const std::string& time) {
  std::string main, ampm;
  split_ampm(time, &main, &ampm);
  lv_label_set_text(g_home_time, main.c_str());
  lv_label_set_text(g_home_ampm, ampm.c_str());
  layout_home_clock();
}

void build_home(lv_obj_t* scr, const CardList& l) {
  const Screensaver& s = state().screensaver();
  g_home_time = ui_label(scr, ui_font(S(type::kDisplay)), theme_text(), "");
  g_home_ampm = ui_label(scr, ui_font_medium(S(26)), theme_text_dim(), "");
  g_home_clock_limit = kDisplayWidth;
  set_home_time(s.time);
  g_home_date = ui_label(scr, ui_font(S(24)), theme_accent(), s.date.c_str());
  lv_obj_align(g_home_date, LV_ALIGN_TOP_MID, 0, S(132));
  lv_obj_add_event_cb(g_home_time, clear_on_delete_cb, LV_EVENT_DELETE, &g_home_time);
  lv_obj_add_event_cb(g_home_ampm, clear_on_delete_cb, LV_EVENT_DELETE, &g_home_ampm);
  lv_obj_add_event_cb(g_home_date, clear_on_delete_cb, LV_EVENT_DELETE, &g_home_date);
  voice_home_hooks(scr, g_home_time);

  std::vector<const Item*> tiles;
  for (const auto& it : l.items) {
    if (drawable(it.type) && tiles.size() < kHomeMaxTiles) tiles.push_back(&it);
  }
  const int top = 184, h = kEuHeight - top - 4;
  const int w = kEuWidth / static_cast<int>(tiles.size());
  for (size_t k = 0; k < tiles.size(); ++k) build_tile_at(scr, *tiles[k], static_cast<int>(k) * w, top, w, h);
}

void build_grid(lv_obj_t* scr, const CardList& l) {
  size_t slot = 0;
  for (const auto& it : l.items) {
    if (slot >= 6) break;
    if (drawable(it.type)) {
      build_tile(scr, it, static_cast<int>(slot % 3), static_cast<int>(slot / 3));
    }
    ++slot;
  }
}

// ---- entities ----

lv_obj_t* small_button(lv_obj_t* parent, int x, int y, int w, int h, const std::string& entity,
                       const char* action) {
  return make_button(parent, x, y, w, h, action_cb, keep(entity + "\n" + action));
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
  const int icon_px = layout.button[0].h >= 80 ? S(40) : S(32);
  for (int k = 0; k < 3; ++k) {
    const Rect& r = layout.button[k];
    cover_button(row, it, f, k, S(r.x), S(r.y), S(r.w), S(r.h), icon_px);
  }
}

void build_row(lv_obj_t* scr, const Item& it, int index, int rh) {
  const int row_h = S(rh);
  constexpr int kRowW = kEuWidth - 20;
  lv_obj_t* row = ui_box(scr, X(10), S(kBodyY + index * rh), S(kRowW), row_h);
  const Ref* r = ref(it);
  attach(row, r, free_ref_cb, LV_EVENT_DELETE);
  const CoverRow cover = cover_row(kRowW, rh);
  const bool shutter = it.type == "shutter";

  // Icon and name; for lights and shades they open the detail popup.
  lv_obj_t* label_area = ui_box(row, 0, 0, S(shutter ? cover.label_w : 270), row_h);
  if (popup_for(it.type) != nullptr) {
    lv_obj_add_flag(label_area, LV_OBJ_FLAG_CLICKABLE);
    attach(label_area, r, detail_cb, LV_EVENT_SHORT_CLICKED);
  }
  lv_obj_t* icon = icon_chip(label_area, S(38), item_icon(it), icon_color(it), lit(it));
  lv_obj_align(icon, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_t* name = ui_label(label_area, ui_font(S(type::kBody)), theme_text(), it.name.c_str());
  lv_obj_set_width(name, S(shutter ? cover.label_w - 50 : 216));
  lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, S(50), 0);

  const int right = S(kEuWidth - 20);
  if (it.type == "light" || it.type == "switch" || it.type == "fan") {
    lv_obj_t* sw = lv_switch_create(row);
    lv_obj_set_size(sw, S(62), S(32));
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -S(4), 0);
    lv_obj_set_style_bg_color(sw, theme_line(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, theme_accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, theme_text_dim(), LV_PART_KNOB);
    lv_obj_set_style_bg_color(sw, theme_on_accent(), LV_PART_KNOB | LV_STATE_CHECKED);
    lv_obj_set_style_pad_all(sw, -S(3), LV_PART_KNOB);
    if (it.value == "1") lv_obj_add_state(sw, LV_STATE_CHECKED);
    attach(sw, r, toggle_cb, LV_EVENT_VALUE_CHANGED);
  } else if (it.type == "shutter") {
    build_shutter_controls(row, it, cover);
  } else if (it.type == "button" || it.type == "input_sel") {
    lv_obj_t* b = small_button(row, right - S(110), (row_h - S(40)) / 2, S(110), S(40), it.entity, "button");
    lv_obj_t* t = ui_label(b, ui_font_medium(S(17)), theme_accent(), it.value.c_str());
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_center(t);
  } else if (it.type == "text" || it.type == "number" || it.type == "timer") {
    std::string v = it.value;
    if (it.type == "number") v = v.substr(0, v.find('|'));
    lv_obj_t* t = ui_label(row, ui_font(S(20)), theme_text(), v.c_str());
    lv_obj_align(t, LV_ALIGN_RIGHT_MID, -S(4), 0);
  }
}

// A page of 1..kMaxCoverColumns covers and nothing else: one column per cover, its icon and
// name on top (tap: the shutter popup), then up / stop / down stacked to the bottom.
void build_cover_columns(lv_obj_t* scr, const std::vector<const Item*>& covers) {
  const Rect area{10, kBodyY, kEuWidth - 20, kBodyH};
  for (size_t k = 0; k < covers.size(); ++k) {
    const Item& it = *covers[k];
    const CoverColumn c = cover_column(area, covers.size(), k);
    const Ref* r = ref(it);
    lv_obj_t* head = ui_box(scr, X(c.header.x), S(c.header.y), S(c.header.w), S(c.header.h));
    attach(head, r, free_ref_cb, LV_EVENT_DELETE);
    lv_obj_add_flag(head, LV_OBJ_FLAG_CLICKABLE);
    attach(head, r, detail_cb, LV_EVENT_SHORT_CLICKED);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, S(8), 0);
    if (it.icon != 0) ui_icon(head, S(28), it.icon, icon_color(it));
    lv_obj_t* name = ui_label(head, ui_font_medium(S(22)), theme_text(), it.name.c_str());
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_max_width(name, S(c.header.w - 40), 0);

    const std::vector<std::string> f = shutter_fields(it);
    if (f.empty()) continue;
    for (int b = 0; b < 3; ++b) {
      const Rect& br = c.button[b];
      cover_button(scr, it, f, b, X(br.x), S(br.y), S(br.w), S(br.h), b == 1 ? S(40) : S(56));
    }
  }
}

void build_entities(lv_obj_t* scr, const CardList& l) {
  // Drawn slots, capped at the 4 rows the add-on sends per page.
  std::vector<const Item*> slots;
  for (const auto& it : l.items) {
    if (slots.size() >= 4) break;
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
  // Rows. A page with covers lets its rows grow into free height so the cover buttons are bigger;
  // other pages keep four fixed rows.
  const int rh = entity_row_height(covers.empty() ? 4 : slots.size(), kBodyH);
  int index = 0;
  for (const Item* it : slots) {
    if (drawable(it->type)) build_row(scr, *it, index, rh);
    ++index;
  }
}

}  // namespace

void build_card_list(lv_obj_t* scr) {
  const CardList& l = state().list();
  g_home_time = g_home_ampm = g_home_date = nullptr;
  if (is_home(state().page(), l)) {
    build_home(scr, l);
    return;
  }
  build_title_bar(scr, l.title, l.prev, l.next);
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
  if (g_home_date != nullptr) lv_label_set_text(g_home_date, s.date.c_str());
}

}  // namespace ui
