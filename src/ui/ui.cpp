// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "ui/ui.h"

#include <deque>
#include <vector>

#include "core/protocol.h"
#include "ui/ui_internal.h"

namespace {

PanelState* g_st = nullptr;
UiSend g_send = nullptr;
std::deque<std::string> g_keep;       // strings referenced by the shown screen
std::deque<std::string> g_keep_next;  // strings for the screen being built
bool g_building = false;
bool g_built = false;
bool g_force = false;
uint32_t g_built_rev = 0;
uint32_t g_clock_rev = 0;
std::string g_built_page;
lv_obj_t* g_offline = nullptr;
// The screen identity (page and title) and when it appeared; a rebuild of the same screen keeps it.
std::string g_screen_key;
std::string g_building_title;
uint32_t g_screen_ms = 0;
bool g_header = false;
bool g_building_header = false;
std::vector<lv_obj_t*> g_nav_hits;

bool touch_down() {
  lv_indev_t* indev = lv_indev_get_next(nullptr);
  return indev != nullptr && lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED;
}

bool is_list(const std::string& p) { return p == "cardGrid" || p == "cardGrid2" || p == "cardEntities"; }

const NavButton* nav_for(lv_dir_t dir) {
  const std::string& p = g_st->page();
  const NavButton* prev = nullptr;
  const NavButton* next = nullptr;
  if (p == "cardThermo") {
    prev = &g_st->thermo().prev;
    next = &g_st->thermo().next;
  } else if (p == "cardData") {
    prev = &g_st->data().prev;
    next = &g_st->data().next;
  } else if (p == "cardDoorbell") {
    return nullptr;  // not part of the page carousel: no swipes
  } else if (p.rfind("card", 0) == 0) {
    prev = &g_st->list().prev;
    next = &g_st->list().next;
  } else {
    return nullptr;
  }
  return dir == LV_DIR_LEFT ? next : (dir == LV_DIR_RIGHT ? prev : nullptr);
}

void gesture_cb(lv_event_t*) {
  lv_indev_t* indev = lv_indev_active();
  if (indev == nullptr) return;
  const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
  const NavButton* nav = nav_for(dir);
  if (nav != nullptr && !nav->entity.empty()) {
    lv_indev_wait_release(indev);
    // A swipe presses that side's nav button, and says it was a swipe (value swipe_next / swipe_prev), so a server
    // can tell it from a tap: Homespeak moves through a page group on a swipe while the left button stays Home. The
    // add-on and older servers read only `button` and navigate as before.
    ui::send(ev_button(nav->entity, "button", dir == LV_DIR_LEFT ? "swipe_next" : "swipe_prev"));
  }
}

void build_unsupported(lv_obj_t* scr) {
  const CardList& l = g_st->list();
  ui::build_title_bar(scr, l.title, l.prev, l.next);
  std::string msg = g_st->page() + " is not supported on this panel yet";
  lv_obj_t* i = ui_icon(scr, S(44), mdi::kAlertCircle, theme_text_faint());
  lv_obj_align(i, LV_ALIGN_CENTER, 0, -S(14));
  lv_obj_t* t = ui_label(scr, ui_font(S(type::kLabel)), theme_text_dim(), msg.c_str());
  lv_obj_align_to(t, i, LV_ALIGN_OUT_BOTTOM_MID, 0, S(10));
}

void rebuild() {
  const std::string page = g_st->page();
  theme_set_background(g_st->dimmode().bg);

  lv_obj_t* old = lv_screen_active();
  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_remove_style_all(scr);
  lv_obj_set_style_bg_color(scr, theme_bg(), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(scr, gesture_cb, LV_EVENT_GESTURE, nullptr);
  ui::voice_screen_hooks(scr);

  if (page != "cardThermo") ui::thermo_page_left();
  if (page != "cardDoorbell") ui::doorbell_page_left();
  if (page != "cardPhoto") ui::photo_page_left();
  g_building = true;
  g_keep_next.clear();
  g_nav_hits.clear();
  g_building_header = false;
  g_building_title.clear();
  if (page == "screensaver") {
    ui::build_screensaver(scr);
  } else if (is_list(page)) {
    ui::build_card_list(scr);
  } else if (page == "cardThermo") {
    ui::build_thermo(scr);
  } else if (page == "cardData") {
    ui::build_data(scr);
  } else if (page == "cardDoorbell") {
    ui::build_doorbell(scr);
  } else if (page == "cardPhoto") {
    ui::build_photo(scr);
  } else if (page == "popupLight") {
    ui::build_popup_light(scr);
  } else if (page == "popupShutter") {
    ui::build_popup_shutter(scr);
  } else if (page == "popupNotify") {
    ui::build_notify(scr);
  } else if (page.rfind("card", 0) == 0) {
    build_unsupported(scr);
  } else {
    ui::build_boot(scr);
  }
  g_building = false;
  // The home/back touch areas win over anything the page drew near them.
  for (lv_obj_t* hit : g_nav_hits) lv_obj_move_foreground(hit);
  g_nav_hits.clear();
  g_header = g_building_header;
  const std::string key = page + "\n" + g_building_title;
  if (key != g_screen_key) {
    g_screen_key = key;
    g_screen_ms = lv_tick_get();
  }

  lv_screen_load(scr);
  if (old != nullptr && old != scr) lv_obj_delete(old);
  g_keep.swap(g_keep_next);
  g_keep_next.clear();

  g_built = true;
  g_force = false;
  g_built_rev = g_st->revision();
  g_clock_rev = g_st->clock_revision();
  g_built_page = page;
}

}  // namespace

namespace ui {

PanelState& state() { return *g_st; }

void send(const std::string& ev) {
  if (g_send != nullptr) g_send(ev);
}

const char* keep(const std::string& s) {
  auto& q = g_building ? g_keep_next : g_keep;
  q.push_back(s);
  return q.back().c_str();
}

void request_rebuild() { g_force = true; }

void note_nav_hit(lv_obj_t* hit) { g_nav_hits.push_back(hit); }

void note_header(const std::string& title) {
  g_building_header = true;
  g_building_title = title;
}

std::string item_name(const std::string& entity) {
  for (const auto& it : g_st->list().items) {
    if (it.entity == entity) return it.name;
  }
  return "";
}

}  // namespace ui

void ui_init(PanelState* state, UiSend send) {
  g_st = state;
  g_send = send;
  lv_indev_t* indev = lv_indev_get_next(nullptr);
  if (indev != nullptr) lv_indev_set_long_press_time(indev, 600);

  // Offline (no MQTT): a small badge in the top right corner, outside the layout grid.
  g_offline = ui_box(lv_layer_top(), 0, 0, S(30), S(30));
  lv_obj_set_style_radius(g_offline, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(g_offline, lv_color_mix(theme_bad(), lv_color_black(), LV_OPA_30), 0);
  lv_obj_set_style_bg_opa(g_offline, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(g_offline, theme_bad(), 0);
  lv_obj_set_style_border_width(g_offline, 1, 0);
  lv_obj_remove_flag(g_offline, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_center(ui_icon(g_offline, S(18), mdi::kCloudOff, theme_bad()));
  lv_obj_align(g_offline, LV_ALIGN_TOP_RIGHT, -6, 6);
  lv_obj_add_flag(g_offline, LV_OBJ_FLAG_HIDDEN);
  rebuild();
}

void ui::refresh_idle_clock() {
  if (g_built_page == "screensaver") ui::update_screensaver_clock();
  if (g_built_page == "cardPhoto" && ui::photo_shown()) ui::update_photo_clock();
}

namespace {
void render(uint32_t now_ms, bool even_under_finger) {
  if (g_st == nullptr) return;
  const bool changed = g_force || g_st->revision() != g_built_rev;
  const bool new_page = g_st->page() != g_built_page;
  // Before the add-on's first page only a forced rebuild (the boot screen's stage row changing) redraws.
  if (changed && (g_st->ready() || !g_built || g_force) && (new_page || g_force || even_under_finger || !touch_down())) {
    rebuild();
  } else if (g_st->clock_revision() != g_clock_rev) {
    g_clock_rev = g_st->clock_revision();
    if (g_built_page == "screensaver") ui::update_screensaver_clock();
    if (g_built_page == "cardPhoto") ui::update_photo_clock();
    if (ui::home_shown()) ui::update_home_clock();
    if (ui::data_shown()) ui::update_data_clock();
  }
  if (g_built_page == "cardData") ui::data_loop();  // one section at a time, without a rebuild
  ui::thermo_loop(now_ms);  // a pending setpoint is sent even after leaving the page
  if (g_built_page == "popupNotify") ui::notify_loop(now_ms);
  if (g_built_page == "cardDoorbell") ui::doorbell_loop(now_ms);
  if (g_built_page == "cardPhoto") ui::photo_loop(now_ms);
}
}  // namespace

void ui_render(uint32_t now_ms) { render(now_ms, false); }

void ui_render_now(uint32_t now_ms) { render(now_ms, true); }

bool ui_header_shown() { return g_header; }

uint32_t ui_screen_shown_ms() { return g_screen_ms; }

void ui_set_offline(bool offline, bool banner) {
  if (g_offline == nullptr) return;
  if (offline) {
    lv_obj_remove_flag(g_offline, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(g_offline, LV_OBJ_FLAG_HIDDEN);
  }
  // The offline page of a screen with no MQTT to fall back to: the last page dimmed under a line saying so. Not
  // clickable, so touches still reach the page (they are dropped while the link is down).
  static lv_obj_t* dim = nullptr;
  const bool show = offline && banner;
  if (show == (dim != nullptr)) return;
  if (!show) {
    lv_obj_delete(dim);
    dim = nullptr;
    return;
  }
  dim = ui_box(lv_layer_top(), 0, 0, kDisplayWidth, kDisplayHeight);
  lv_obj_set_style_bg_color(dim, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(dim, LV_OPA_50, 0);
  lv_obj_remove_flag(dim, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* pill = ui_box(dim, 0, 0, S(420), S(52));
  lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(pill, theme_surface(), 0);
  lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(pill, theme_bad(), 0);
  lv_obj_set_style_border_width(pill, 1, 0);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(pill, LV_ALIGN_BOTTOM_MID, 0, -S(24));
  lv_obj_t* t = ui_label(pill, ui_font_medium(S(20)), theme_text(), "Homespeak unreachable · reconnecting");
  lv_obj_center(t);
  lv_obj_move_foreground(g_offline);
}
