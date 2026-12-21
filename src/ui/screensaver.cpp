// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Screensaver: clock, date, current weather and the forecast row. A tap on it is handled
// before the UI (TouchGate) and sends bExit.
#include "core/clock_source.h"
#include "ui/timer_screens.h"
#include "ui/ui_internal.h"

namespace ui {

namespace {

lv_obj_t* g_time = nullptr;
lv_obj_t* g_ampm = nullptr;  // AM/PM, small beside the clock (as on the home page); empty for a 24-hour clock
lv_obj_t* g_extra = nullptr;
lv_obj_t* g_date = nullptr;
lv_obj_t* g_alarm = nullptr;  // the next alarm within 12 hours (#94), under the date

void weather_icon(lv_obj_t* parent, const WeatherSlot& w, int px) {
  if (w.icon != 0) {
    ui_icon(parent, px, w.icon, rgb565_to_lv(w.color));
  } else {
    ui_label(parent, ui_font(px / 2), rgb565_to_lv(w.color), w.icon_text.c_str());
  }
}

lv_obj_t* column(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* c = ui_box(parent, x, y, w, h);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  return c;
}

// "10:58 PM" as a large "10:58" with a small "PM" at its baseline, then the add-on's extra text after it.
void set_time(const Screensaver& s) {
  std::string main, ampm;
  split_ampm(s.time, &main, &ampm);
  lv_label_set_text(g_time, main.c_str());
  lv_label_set_text(g_ampm, ampm.c_str());
  lv_obj_align_to(g_ampm, g_time, LV_ALIGN_OUT_RIGHT_BOTTOM, S(6), -S(18));
  lv_label_set_text(g_extra, s.time_extra.c_str());
  lv_obj_align_to(g_extra, ampm.empty() ? g_time : g_ampm, LV_ALIGN_OUT_RIGHT_BOTTOM, S(6), ampm.empty() ? -S(18) : 0);
}

}  // namespace

void build_screensaver(lv_obj_t* scr) {
  const Screensaver& s = state().screensaver();

  g_time = ui_label(scr, ui_font(S(type::kDisplay)), theme_text(), "");
  lv_obj_set_pos(g_time, X(14), S(4));
  g_ampm = ui_label(scr, ui_font_medium(S(26)), theme_text_dim(), "");
  g_extra = ui_label(scr, ui_font(S(20)), theme_text_dim(), "");
  set_time(s);
  g_date = ui_label(scr, ui_font(S(26)), theme_accent(), s.date.c_str());
  lv_obj_set_pos(g_date, X(18), S(122));
  g_alarm = timer_ui_alarm_row(scr, S(22), theme_text_dim());
  lv_obj_set_pos(g_alarm, X(18), S(152));

  // Status icons (screensaver statusIcon1/2) in the top corners.
  for (int k = 0; k < 2; ++k) {
    if (s.status_icon[k] == 0) continue;
    lv_obj_t* i = ui_icon(scr, S(24), s.status_icon[k], rgb565_to_lv(s.status_color[k]));
    lv_obj_set_pos(i, k == 0 ? X(4) : X(kEuWidth - 60), S(2));
  }

  if (s.weather.empty()) return;
  // Current conditions, top right.
  lv_obj_t* now = column(scr, X(330), S(14), S(140), S(140));
  weather_icon(now, s.weather[0], S(80));
  ui_label(now, ui_font(S(28)), theme_text(), s.weather[0].value.c_str());

  // Forecast row along the bottom.
  const size_t n = s.weather.size() > 5 ? 4 : s.weather.size() - 1;
  if (n == 0) return;
  const int col_w = kEuWidth / static_cast<int>(n);
  lv_obj_t* rule = ui_box(scr, X(10), S(180), S(kEuWidth - 20), 2);
  lv_obj_set_style_bg_color(rule, theme_line(), 0);
  lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
  for (size_t k = 0; k < n; ++k) {
    const WeatherSlot& w = s.weather[k + 1];
    lv_obj_t* c = column(scr, X(static_cast<int>(k) * col_w), S(192), S(col_w), S(124));
    ui_label(c, ui_font(S(20)), theme_text_dim(), w.name.c_str());
    weather_icon(c, w, S(48));
    ui_label(c, ui_font(S(22)), theme_text(), w.value.c_str());
  }
}

void update_screensaver_clock() {
  const Screensaver& s = state().screensaver();
  if (g_time != nullptr && g_ampm != nullptr && g_extra != nullptr) set_time(s);
  if (g_date != nullptr) lv_label_set_text(g_date, s.date.c_str());
  timer_ui_alarm_row_update(g_alarm);
}

}  // namespace ui
