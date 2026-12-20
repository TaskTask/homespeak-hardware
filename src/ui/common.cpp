// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Title bars and buttons shared by the pages.
#include "core/protocol.h"
#include "ui/ui_internal.h"

namespace ui {

namespace {

void nav_cb(lv_event_t* e) {
  const char* entity = static_cast<const char*>(lv_event_get_user_data(e));
  send(ev_button(entity, "button"));
}

void popup_exit_cb(lv_event_t* e) {
  const std::string exit_entity = static_cast<const char*>(lv_event_get_user_data(e));
  if (exit_entity == "popupNotify") {
    send(ev_button(exit_entity, "bExit"));
  } else {
    // The Nextion sends "<popup>,bExit", but the add-on answers bExit by popping its
    // card history, so closing a popup would jump to the previously visited card.
    // renderCurrentPage keeps the card and ends the add-on's popup updates.
    send(ev_render_current_page());
  }
  // Show the card again at once; the add-on answers with the page to show.
  state().close_detail();
  request_rebuild();
}

void nav_button(lv_obj_t* scr, const NavButton& n, bool left, const Scale& sc) {
  if (n.entity.empty()) return;
  make_nav_tile(scr, left, n.icon, rgb565_to_lv(n.color), nav_cb, keep(n.entity), sc);
}

// The touch area presses and releases its tile, so the tile shows the pressed colour.
void nav_hit_cb(lv_event_t* e) {
  lv_obj_t* tile = static_cast<lv_obj_t*>(lv_event_get_user_data(e));
  if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
    lv_obj_add_state(tile, LV_STATE_PRESSED);
  } else {
    lv_obj_remove_state(tile, LV_STATE_PRESSED);
  }
}

}  // namespace

lv_obj_t* make_button(lv_obj_t* parent, int x, int y, int w, int h, lv_event_cb_t cb, const void* user) {
  lv_obj_t* b = ui_surface(parent, x, y, w, h, S(radius::kButton));
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  ui_pressable(b);
  if (cb != nullptr) lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, const_cast<void*>(user));
  return b;
}

void set_button_disabled(lv_obj_t* b) {
  lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(b, theme_bg(), 0);
}

void set_button_primary(lv_obj_t* b) {
  lv_obj_set_style_bg_color(b, theme_accent(), 0);
  lv_obj_set_style_border_color(b, theme_accent(), 0);
  lv_obj_set_style_bg_color(b, lv_color_mix(theme_accent(), theme_bg(), LV_OPA_70), LV_STATE_PRESSED);
}

lv_obj_t* icon_chip(lv_obj_t* parent, int px, uint32_t icon, lv_color_t color, bool lit) {
  lv_obj_t* chip = ui_box(parent, 0, 0, px, px);
  lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(chip, lit ? lv_color_mix(color, theme_surface(), LV_OPA_20) : theme_line(), 0);
  lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
  lv_obj_remove_flag(chip, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_center(ui_icon(chip, px * 6 / 10, icon, color));
  return chip;
}

lv_obj_t* make_nav_tile(lv_obj_t* scr, bool left, uint32_t icon, lv_color_t color, lv_event_cb_t cb, const void* user,
                        const Scale& sc) {
  const int w = sc.s(kNavTile.w), h = sc.s(kNavTile.h), y = sc.s(kNavTile.y);
  const int x = left ? sc.x(kNavTile.x) : sc.x(sc.w - kNavTile.x) - w;
  // Touch area: from the panel's side and top edges to 24 px past the tile, down to kNavHitBottom
  // (the dead band under it takes no taps; core/layout.h).
  const int panel_w = 2 * sc.margin + sc.s(sc.w);
  const int hit_w = sc.x(kNavTile.x) + w + sc.s(16), hit_h = sc.s(kNavHitBottom);
  lv_obj_t* hit = lv_obj_create(scr);
  lv_obj_remove_style_all(hit);
  const int hit_x = left ? 0 : panel_w - hit_w;
  lv_obj_set_pos(hit, hit_x, 0);
  lv_obj_set_size(hit, hit_w, hit_h);
  lv_obj_remove_flag(hit, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(hit, cb, LV_EVENT_SHORT_CLICKED, const_cast<void*>(user));

  lv_obj_t* tile = make_button(hit, x - hit_x, y, w, h, nullptr, nullptr);
  lv_obj_remove_flag(tile, LV_OBJ_FLAG_CLICKABLE);  // the touch area takes the taps
  lv_obj_add_event_cb(hit, nav_hit_cb, LV_EVENT_PRESSED, tile);
  lv_obj_add_event_cb(hit, nav_hit_cb, LV_EVENT_RELEASED, tile);
  lv_obj_add_event_cb(hit, nav_hit_cb, LV_EVENT_PRESS_LOST, tile);
  lv_obj_set_style_radius(tile, sc.s(radius::kTile), 0);
  lv_obj_center(ui_icon(tile, sc.s(30), icon, color));
  note_nav_hit(hit);
  set_header_scale(sc);
  return tile;
}

lv_obj_t* make_title(lv_obj_t* scr, const std::string& title, const Scale& sc) {
  note_header(title);
  set_header_scale(sc);
  const lv_font_t* font = ui_font_medium(sc.s(type::kTitle));
  lv_obj_t* t = ui_label(scr, font, theme_text(), title.c_str());
  lv_obj_set_width(t, sc.s(320));
  lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, sc.s(kNavTile.y + kNavTile.h / 2) - lv_font_get_line_height(font) / 2);
  return t;
}

void build_title_bar(lv_obj_t* scr, const std::string& title, const NavButton& prev, const NavButton& next,
                     const Scale& sc) {
  make_title(scr, title, sc);
  nav_button(scr, prev, true, sc);
  nav_button(scr, next, false, sc);
}

void build_popup_bar(lv_obj_t* scr, const std::string& title, const char* exit_entity) {
  make_nav_tile(scr, true, mdi::kChevronLeft, theme_text(), popup_exit_cb, exit_entity);
  make_title(scr, title);
}

}  // namespace ui
