// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Detail popups: popupLight, popupShutter, popupNotify. The panel opens the first two
// itself (pageOpenDetail); the add-on fills them with entityUpdateDetail.
#include <cmath>
#include <cstdio>

#include "core/protocol.h"
#include "ui/ui_internal.h"

namespace ui {

namespace {

constexpr int kWheel = P(300);  // colour wheel diameter, panel px (300 on the 4.3")

// ---- shared ----

void action_cb(lv_event_t* e) {
  // user data is "<entity>\n<action>[\n<value>]"
  const std::string s = static_cast<const char*>(lv_event_get_user_data(e));
  const size_t a = s.find('\n');
  const size_t b = s.find('\n', a + 1);
  const std::string action = s.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
  send(ev_button(s.substr(0, a), action, b == std::string::npos ? std::string() : s.substr(b + 1)));
}

const char* action(const std::string& entity, const char* act, const std::string& value = {}) {
  std::string s = entity + "\n" + act;
  if (!value.empty()) s += "\n" + value;
  return keep(s);
}

void slider_release_cb(lv_event_t* e) {
  // user data is "<entity>\n<action>"; the slider's value is appended.
  const std::string s = static_cast<const char*>(lv_event_get_user_data(e));
  const size_t a = s.find('\n');
  lv_obj_t* sl = lv_event_get_target_obj(e);
  send(ev_button(s.substr(0, a), s.substr(a + 1), std::to_string(lv_slider_get_value(sl))));
}

void slider_label_cb(lv_event_t* e) {
  lv_obj_t* sl = lv_event_get_target_obj(e);
  lv_obj_t* label = static_cast<lv_obj_t*>(lv_event_get_user_data(e));
  lv_label_set_text_fmt(label, "%d%%", static_cast<int>(lv_slider_get_value(sl)));
}

// A titled slider row: label on the left, value on the right, slider below.
lv_obj_t* slider_row(lv_obj_t* scr, int x, int y, int w, const std::string& title, int value,
                     const std::string& entity, const char* act, bool show_pct) {
  lv_obj_t* t = ui_label(scr, ui_font(S(18)), theme_text_dim(), title.c_str());
  lv_obj_set_pos(t, x, y);
  lv_obj_t* v = nullptr;
  if (show_pct) {
    v = ui_label(scr, ui_font(S(18)), theme_text(), "");
    lv_label_set_text_fmt(v, "%d%%", value);
    lv_obj_set_pos(v, x + w - S(50), y);
  }
  lv_obj_t* sl = lv_slider_create(scr);
  lv_obj_set_pos(sl, x + S(8), y + S(30));
  lv_obj_set_size(sl, w - S(16), S(16));
  lv_slider_set_range(sl, 0, 100);
  lv_slider_set_value(sl, value < 0 ? 0 : value, LV_ANIM_OFF);
  lv_obj_set_ext_click_area(sl, S(18));
  lv_obj_set_style_bg_color(sl, theme_line(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(sl, theme_accent(), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(sl, theme_text(), LV_PART_KNOB);
  lv_obj_set_style_border_color(sl, theme_accent(), LV_PART_KNOB);
  lv_obj_set_style_border_width(sl, S(3), LV_PART_KNOB);
  lv_obj_set_style_pad_all(sl, S(7), LV_PART_KNOB);
  lv_obj_add_event_cb(sl, slider_release_cb, LV_EVENT_RELEASED, const_cast<char*>(action(entity, act)));
  if (v != nullptr) lv_obj_add_event_cb(sl, slider_label_cb, LV_EVENT_VALUE_CHANGED, v);
  return sl;
}

lv_obj_t* icon_button(lv_obj_t* scr, int x, int y, int w, int h, uint32_t icon, bool enabled, const char* user) {
  lv_obj_t* b = make_button(scr, x, y, w, h, action_cb, user);
  lv_obj_center(ui_icon(b, S(32), icon, enabled ? theme_text() : theme_text_faint()));
  if (!enabled) set_button_disabled(b);
  return b;
}

// ---- light ----

void hsv_to_rgb(float h, float s, float v, uint8_t& r, uint8_t& g, uint8_t& b) {
  const float c = v * s;
  const float hp = h / 60.f;
  const float x = c * (1.f - std::fabs(std::fmod(hp, 2.f) - 1.f));
  float r1 = 0, g1 = 0, b1 = 0;
  if (hp < 1) { r1 = c; g1 = x; }
  else if (hp < 2) { r1 = x; g1 = c; }
  else if (hp < 3) { g1 = c; b1 = x; }
  else if (hp < 4) { g1 = x; b1 = c; }
  else if (hp < 5) { r1 = x; b1 = c; }
  else { r1 = c; b1 = x; }
  const float m = v - c;
  r = static_cast<uint8_t>((r1 + m) * 255.f);
  g = static_cast<uint8_t>((g1 + m) * 255.f);
  b = static_cast<uint8_t>((b1 + m) * 255.f);
}

void wheel_free_cb(lv_event_t* e) { lv_free(lv_event_get_user_data(e)); }

void wheel_click_cb(lv_event_t* e) {
  lv_obj_t* canvas = lv_event_get_target_obj(e);
  lv_indev_t* indev = lv_indev_active();
  if (indev == nullptr) return;
  lv_point_t p;
  lv_indev_get_point(indev, &p);
  lv_area_t a;
  lv_obj_get_coords(canvas, &a);
  const int x = p.x - a.x1, y = p.y - a.y1;
  const float r = kWheel / 2.f;
  if (std::hypot(x - r, y - r) > r) return;
  char v[32];
  std::snprintf(v, sizeof(v), "%d|%d|%d", x, y, kWheel);
  send(ev_button(state().light().entity, "colorWheel", v));
}

// A hue/saturation disc, matching the add-on's pos_to_color (hue = angle, saturation = radius).
void build_wheel(lv_obj_t* scr, int x, int y) {
  const size_t bytes = static_cast<size_t>(kWheel) * kWheel * 2;
  auto* buf = static_cast<uint16_t*>(lv_malloc(bytes));
  if (buf == nullptr) return;
  const lv_color_t bg = theme_bg();
  const uint16_t bg565 = lv_color_to_u16(bg);
  const float r = kWheel / 2.f;
  for (int py = 0; py < kWheel; ++py) {
    for (int px = 0; px < kWheel; ++px) {
      const float dx = (px - r) / r, dy = (r - py) / r;
      const float d = std::sqrt(dx * dx + dy * dy);
      uint16_t c = bg565;
      if (d <= 1.f) {
        float h = std::atan2(dy, dx) * 180.f / 3.14159265f;
        if (h < 0) h += 360.f;
        uint8_t rr, gg, bb;
        hsv_to_rgb(h, d, 1.f, rr, gg, bb);
        c = lv_color_to_u16(lv_color_make(rr, gg, bb));
      }
      buf[py * kWheel + px] = c;
    }
  }
  lv_obj_t* canvas = lv_canvas_create(scr);
  lv_canvas_set_buffer(canvas, buf, kWheel, kWheel, LV_COLOR_FORMAT_RGB565);
  lv_obj_set_pos(canvas, x, y);
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(canvas, wheel_click_cb, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(canvas, wheel_free_cb, LV_EVENT_DELETE, buf);
}

}  // namespace

void build_popup_light(lv_obj_t* scr) {
  const PopupLight& p = state().light();
  std::string name = item_name(p.entity);
  build_popup_bar(scr, name.empty() ? "Light" : name, "popupLight");

  // Power button. Everything starts at kBodyTop, under the header's dead band.
  const lv_color_t on_color = theme_accent();
  const int power_eu = p.color_enabled ? 120 : 130;  // with colour, two sliders go under it
  lv_obj_t* power = make_button(scr, X(14), S(kBodyTop), S(power_eu), S(power_eu), action_cb,
                                action(p.entity, "OnOff", p.on ? "0" : "1"));
  lv_obj_set_style_radius(power, S(radius::kTile), 0);
  if (p.on) {
    lv_obj_set_style_bg_color(power, lv_color_mix(on_color, theme_surface(), LV_OPA_20), 0);
    lv_obj_set_style_border_color(power, lv_color_mix(on_color, theme_surface(), LV_OPA_50), 0);
  }
  lv_obj_center(ui_icon(power, S(72), 0xF0335 /* lightbulb */, p.on ? on_color : theme_text_faint()));
  lv_obj_t* state_l = ui_label(scr, ui_font(S(18)), theme_text_dim(), p.on ? "On" : "Off");
  lv_obj_align_to(state_l, power, LV_ALIGN_OUT_BOTTOM_MID, 0, S(8));

  const int sx = X(164), sw = S(kEuWidth - 164 - 14);
  int y = S(kBodyTop);
  if (p.color_enabled) {
    // Colour wheel on the right; the sliders go under the power button.
    build_wheel(scr, X(kEuWidth - 14) - kWheel, S(kBodyTop));
  }
  const int slider_x = p.color_enabled ? X(14) : sx;
  const int slider_w = p.color_enabled ? S(kEuWidth - 28) - kWheel - S(10) : sw;
  if (p.color_enabled) y = S(kBodyTop + power_eu + 30);
  if (p.brightness >= 0) {
    slider_row(scr, slider_x, y, slider_w, p.lbl_brightness, p.brightness, p.entity, "brightnessSlider", true);
    y += S(p.color_enabled ? 46 : 70);
  }
  if (p.color_temp >= 0) {
    slider_row(scr, slider_x, y, slider_w, p.lbl_color_temp, p.color_temp, p.entity, "colorTempSlider", false);
  }
  if (p.brightness < 0 && p.color_temp < 0 && !p.color_enabled) {
    lv_obj_t* t = ui_label(scr, ui_font(S(18)), theme_text_dim(), p.on ? "" : "Turn the light on to adjust it");
    lv_obj_set_pos(t, sx, S(kBodyTop + 54));
  }
}

void build_popup_shutter(lv_obj_t* scr) {
  const PopupShutter& s = state().shutter();
  std::string name = item_name(s.entity);
  build_popup_bar(scr, name.empty() ? "Cover" : name, "popupShutter");

  lv_obj_t* icon = ui_icon(scr, S(72), s.icon, theme_text());
  lv_obj_set_pos(icon, X(30), S(kBodyTop + 2));
  lv_obj_t* pos = ui_label(scr, ui_font(S(18)), theme_text_dim(), s.pos_text.c_str());
  lv_obj_align_to(pos, icon, LV_ALIGN_OUT_BOTTOM_MID, 0, S(4));

  const int sx = X(150), sw = S(kEuWidth - 150 - 14);
  if (s.position >= 0) slider_row(scr, sx, S(kBodyTop), sw, s.pos_label, s.position, s.entity, "positionSlider", true);

  // Up / stop / down.
  const uint32_t icons[3] = {s.icon_up, s.icon_stop, s.icon_down};
  const bool en[3] = {s.up_en, s.stop_en, s.down_en};
  static const char* kActs[3] = {"up", "stop", "down"};
  const int bw = S(92), gap = S(12);
  for (int k = 0; k < 3; ++k) {
    if (icons[k] == 0) continue;
    icon_button(scr, sx + k * (bw + gap), S(kBodyTop + 74), bw, S(64), icons[k], en[k], action(s.entity, kActs[k]));
  }

  if (s.tilt_label.empty()) return;
  lv_obj_t* tl = ui_label(scr, ui_font(S(18)), theme_text_dim(), s.tilt_label.c_str());
  lv_obj_set_pos(tl, X(14), S(218));
  static const char* kTilt[3] = {"tiltOpen", "tiltStop", "tiltClose"};
  const int tbw = S(64);
  for (int k = 0; k < 3; ++k) {
    if (s.tilt_icon[k] == 0) continue;
    icon_button(scr, X(14) + k * (tbw + S(8)), S(244), tbw, S(56), s.tilt_icon[k], s.tilt_en[k],
                action(s.entity, kTilt[k]));
  }
  if (s.tilt) slider_row(scr, X(250), S(236), S(kEuWidth - 250 - 14), "", s.tilt_pos, s.entity, "tiltSlider", true);
}

// ---- notify ----

namespace {
uint32_t g_notify_until = 0;
std::string g_notify_id;
}  // namespace

void build_notify(lv_obj_t* scr) {
  const Notify& n = state().notify();
  build_popup_bar(scr, "", "popupNotify");
  lv_obj_t* h = ui_label(scr, ui_font_medium(S(type::kHeadline)), rgb565_to_lv(n.heading_color), n.heading.c_str());
  lv_obj_set_width(h, S(kEuWidth - 40));
  lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(h, LV_ALIGN_TOP_MID, 0, S(kBodyTop));
  lv_obj_t* t = ui_label(scr, ui_font(S(20)), rgb565_to_lv(n.text_color), n.text.c_str());
  lv_obj_set_width(t, S(kEuWidth - 60));
  lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, S(kBodyTop + 50));

  const std::string* labels[2] = {&n.b1, &n.b2};
  static const char* kVals[2] = {"no", "yes"};
  int shown = 0;
  for (int k = 0; k < 2; ++k) shown += !labels[k]->empty();
  int x = X(kEuWidth / 2) - (shown * S(170) + (shown - 1) * S(20)) / 2;
  for (int k = 0; k < 2; ++k) {
    if (labels[k]->empty()) continue;
    lv_obj_t* b = make_button(scr, x, S(240), S(170), S(60), action_cb, action(n.id, "notifyAction", kVals[k]));
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    // The last button is the main action (the add-on puts "yes" or the only choice there).
    const bool primary = k == 1 || labels[1]->empty();
    if (primary) set_button_primary(b);
    lv_obj_center(ui_label(b, ui_font_medium(S(type::kBody)), primary ? theme_on_accent() : theme_text(),
                           labels[k]->c_str()));
    x += S(190);
  }
  if (n.id != g_notify_id) {
    g_notify_id = n.id;
    g_notify_until = n.timeout_s ? lv_tick_get() + n.timeout_s * 1000u : 0;
  }
}

void notify_loop(uint32_t now_ms) {
  (void)now_ms;
  if (g_notify_until == 0 || static_cast<int32_t>(lv_tick_get() - g_notify_until) < 0) return;
  g_notify_until = 0;
  send(ev_button("popupNotify", "bExit"));
  state().close_detail();
  request_rebuild();
}

}  // namespace ui
