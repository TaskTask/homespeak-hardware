// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// cardThermo, simplified: one status line, the setpoint between big -/+ buttons, an On/Off
// button and a Mode button. Mode opens a local mode screen (the panel's own page; the add-on
// still thinks cardThermo is shown) listing the entity's modes.
#include <cstdio>

#include "board/mode_store.h"
#include "core/climate.h"
#include "core/interaction.h"
#include "core/layout.h"
#include "core/protocol.h"
#include "ui/ui_internal.h"

namespace ui {

namespace {

SetpointDebounce g_debounce;
std::string g_entity;  // entity the pending setpoint belongs to
int g_target = 0;      // tenths; the high setpoint when dual
int g_target2 = -1;    // tenths; the low setpoint when dual, else -1
int g_selected = 0;    // dual: 0 = high, 1 = low
bool g_off = false;
lv_obj_t* g_value[2] = {nullptr, nullptr};

bool g_modes_open = false;
std::string g_modes_entity;

std::string fmt_temp(int tenths, int step) {
  const Thermo& t = state().thermo();
  // The add-on sends 0 for a climate entity with no setpoint: show it as unknown.
  if (t.max > t.min && (tenths < t.min || tenths > t.max)) return "--";
  char buf[16];
  if (tenths % 10 == 0 && step % 10 == 0) {
    std::snprintf(buf, sizeof(buf), "%d°", tenths / 10);
  } else {
    std::snprintf(buf, sizeof(buf), "%.1f°", tenths / 10.0);
  }
  return buf;
}

void show_values() {
  const Thermo& t = state().thermo();
  if (g_value[0] != nullptr) lv_label_set_text(g_value[0], fmt_temp(g_target, t.step).c_str());
  if (g_value[1] != nullptr) lv_label_set_text(g_value[1], fmt_temp(g_target2, t.step).c_str());
  for (int k = 0; k < 2; ++k) {
    if (g_value[k] == nullptr) continue;
    const bool bright = !g_off && (g_target2 < 0 || k == g_selected);
    lv_obj_set_style_text_color(g_value[k], bright ? theme_text() : theme_text_dim(), 0);
  }
}

void step_cb(lv_event_t* e) {
  const int dir = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  const Thermo& t = state().thermo();
  int& v = (g_target2 >= 0 && g_selected == 1) ? g_target2 : g_target;
  v = step_setpoint(v, t.step, t.min, t.max, dir);
  g_entity = t.entity;
  g_debounce.press(v, lv_tick_get());
  show_values();
}

void select_cb(lv_event_t* e) {
  g_selected = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  show_values();
}

void set_mode(const std::string& mode) {
  if (mode.empty()) return;
  send(ev_button(state().thermo().entity, "hvac_action", mode));
}

void power_cb(lv_event_t*) {
  const Thermo& t = state().thermo();
  if (thermo_is_off(t)) {
    set_mode(thermo_resume_mode(t.modes, mode_store_get(t.entity)));
  } else {
    set_mode("off");
  }
}

void open_modes_cb(lv_event_t*) {
  g_modes_open = true;
  g_modes_entity = state().thermo().entity;
  request_rebuild();
}

void close_modes() {
  g_modes_open = false;
  request_rebuild();
}

void back_cb(lv_event_t*) { close_modes(); }

void pick_mode_cb(lv_event_t* e) {
  set_mode(static_cast<const char*>(lv_event_get_user_data(e)));
  close_modes();
}

lv_obj_t* button_at(lv_obj_t* scr, const Rect& r, lv_event_cb_t cb, const void* user) {
  return make_button(scr, X(r.x), S(r.y), S(r.w), S(r.h), cb, user);
}

lv_color_t mode_color(const ThermoMode& m) { return rgb565_to_lv(m.color); }

const ThermoMode* active_mode(const Thermo& t) {
  for (const auto& m : t.modes) {
    if (m.active) return &m;
  }
  return nullptr;
}

void build_modes(lv_obj_t* scr, const Thermo& t) {
  make_nav_tile(scr, true, mdi::kChevronLeft, theme_text(), back_cb, nullptr);
  make_title(scr, t.title + " mode");

  const Rect area{10, kBodyTop, kEuWidth - 20, kEuHeight - kBodyTop - 6};
  const size_t n = t.modes.size();
  for (size_t k = 0; k < n; ++k) {
    const ThermoMode& m = t.modes[k];
    lv_obj_t* b = button_at(scr, mode_button(area, n, k), pick_mode_cb, keep(m.mode));
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(b, S(4), 0);
    if (m.active) {
      lv_obj_set_style_border_color(b, mode_color(m), 0);
      lv_obj_set_style_border_width(b, S(3), 0);
    }
    ui_icon(b, S(44), m.icon, m.active ? mode_color(m) : theme_text_dim());
    ui_label(b, ui_font_medium(S(22)), m.active ? theme_text() : theme_text_dim(), hvac_mode_label(m.mode).c_str());
  }
}

void build_main(lv_obj_t* scr, const Thermo& t) {
  build_title_bar(scr, t.title, t.prev, t.next);
  const ThermoLayout L = thermo_layout();
  g_off = thermo_is_off(t);

  // Status line: what it is doing now, and the room temperature.
  std::string status = thermo_status(t);
  if (!t.current.empty()) status += (status.empty() ? "" : "  ·  ") + t.current;
  lv_obj_t* st = ui_label(scr, ui_font_medium(S(24)), theme_text_dim(), status.c_str());
  lv_obj_set_width(st, S(L.status.w));
  lv_obj_set_style_text_align(st, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(st, X(L.status.x), S(L.status.y + 4));

  // The setpoint(s), dimmed while off.
  if (g_target2 < 0) {
    g_value[0] = ui_label(scr, ui_font(S(type::kHero)), theme_text(), "");
    lv_obj_set_width(g_value[0], S(L.setpoint.w));
    lv_obj_set_style_text_align(g_value[0], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_value[0], X(L.setpoint.x), S(L.setpoint.y + 20));
  } else {
    const int h = L.setpoint.h / 2;
    for (int k = 0; k < 2; ++k) {
      lv_obj_t* b = button_at(scr, {L.setpoint.x, L.setpoint.y + k * h, L.setpoint.w, h}, select_cb,
                              reinterpret_cast<void*>(static_cast<intptr_t>(k)));
      lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
      g_value[k] = ui_label(b, ui_font(S(44)), theme_text(), "");
      lv_obj_center(g_value[k]);
    }
  }
  show_values();

  lv_obj_t* minus = button_at(scr, L.minus, step_cb, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
  lv_obj_set_style_radius(minus, S(radius::kTile) * 2, 0);
  lv_obj_center(ui_icon(minus, S(52), mdi::kMinus, theme_accent()));
  lv_obj_t* plus = button_at(scr, L.plus, step_cb, reinterpret_cast<void*>(static_cast<intptr_t>(1)));
  lv_obj_set_style_radius(plus, S(radius::kTile) * 2, 0);
  lv_obj_center(ui_icon(plus, S(52), mdi::kPlus, theme_accent()));

  // On/Off: off sets hvac_mode off; on resumes the last mode this panel saw (or cool, else the first non-off one).
  const bool can_turn_on = !thermo_resume_mode(t.modes, "").empty();
  lv_obj_t* pw = button_at(scr, L.power, power_cb, nullptr);
  lv_obj_set_flex_flow(pw, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(pw, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(pw, S(10), 0);
  const ThermoMode* am = active_mode(t);
  if (!g_off && am != nullptr) {
    lv_obj_set_style_border_color(pw, mode_color(*am), 0);
    lv_obj_set_style_border_width(pw, S(3), 0);
  }
  ui_icon(pw, S(36), mdi::kPower, g_off ? theme_text_dim() : (am ? mode_color(*am) : theme_text()));
  ui_label(pw, ui_font_medium(S(24)), theme_text(), g_off ? "Turn on" : "Turn off");
  if (g_off && !can_turn_on) set_button_disabled(pw);

  // Mode: the current mode, opening the mode screen.
  lv_obj_t* md = button_at(scr, L.mode, open_modes_cb, nullptr);
  lv_obj_t* cap = ui_label(md, ui_font(S(type::kCaption)), theme_text_faint(), "Mode");
  lv_obj_align(cap, LV_ALIGN_TOP_MID, 0, S(10));
  const std::string cur = am != nullptr ? hvac_mode_label(am->mode) : std::string("--");
  lv_obj_t* val = ui_label(md, ui_font_medium(S(26)), theme_text(), cur.c_str());
  lv_obj_align(val, LV_ALIGN_BOTTOM_MID, 0, -S(12));
  if (t.modes.empty()) lv_obj_remove_flag(md, LV_OBJ_FLAG_CLICKABLE);
}

}  // namespace

void build_thermo(lv_obj_t* scr) {
  const Thermo& t = state().thermo();

  if (!(g_debounce.pending() && g_entity == t.entity)) {
    g_debounce.cancel();
    g_target = t.target;
    g_target2 = t.target2;
  }
  g_value[0] = g_value[1] = nullptr;

  // Remember the running mode, so On can resume it (also after a reboot).
  const std::string active = thermo_active_mode(t);
  if (!active.empty() && active != "off") mode_store_put(t.entity, active);

  if (g_modes_open && g_modes_entity != t.entity) g_modes_open = false;
  if (g_modes_open) {
    build_modes(scr, t);
  } else {
    build_main(scr, t);
  }
}

void thermo_page_left() { g_modes_open = false; }

void thermo_loop(uint32_t now_ms) {
  (void)now_ms;
  int v = 0;
  if (!g_debounce.due(lv_tick_get(), &v)) return;
  if (g_target2 >= 0) {
    send(ev_button(g_entity, "tempUpdHighLow", std::to_string(g_target) + "|" + std::to_string(g_target2)));
  } else {
    send(ev_button(g_entity, "tempUpd", std::to_string(v)));
  }
}

}  // namespace ui
