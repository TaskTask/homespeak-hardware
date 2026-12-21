// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Shared between the page builders. Not part of the UI's public interface.
#include <lvgl.h>

#include <cstdint>
#include <string>

#include "core/layout.h"
#include "core/page_model.h"
#include "ui/theme.h"
#include "ui/ui.h"

namespace ui {

PanelState& state();
void send(const std::string& ev);
// Keeps a string alive until the page is rebuilt; for event user data.
const char* keep(const std::string& s);
// Asks for a rebuild on the next ui_render (after a local change such as closing a popup).
void request_rebuild();

// Title bar with the card's prev/next arrows as tiles (EU height kTitleH, core/layout.h).
// `sc`: the scale it is drawn at (the list pages' density; the fixed scale for every other page).
void build_title_bar(lv_obj_t* scr, const std::string& title, const NavButton& prev, const NavButton& next,
                     const Scale& sc = Scale{});
// Title bar for a popup: a back button that closes it, and the entity's name.
void build_popup_bar(lv_obj_t* scr, const std::string& title, const char* exit_entity);
// A header nav tile (kNavTile, or its mirror on the right) with an icon, plus an invisible touch
// area from the tile out to the panel's top corner and down to the body. Returns the tile.
lv_obj_t* make_nav_tile(lv_obj_t* scr, bool left, uint32_t icon, lv_color_t color, lv_event_cb_t cb, const void* user,
                        const Scale& sc = Scale{});
// Called by make_nav_tile and make_title while a page is built: the nav touch areas are raised over
// the page's content once it is built, and a page with a title has the header's dead band.
void note_nav_hit(lv_obj_t* hit);
void note_header(const std::string& title);
// A title centred in the title bar.
lv_obj_t* make_title(lv_obj_t* scr, const std::string& title, const Scale& sc = Scale{});
// Name of the card item with this entity id (for popup titles), or "".
std::string item_name(const std::string& entity);

// A rounded, clickable button: a surface with the pressed look. `user` is passed to cb as event user data.
lv_obj_t* make_button(lv_obj_t* parent, int x, int y, int w, int h, lv_event_cb_t cb, const void* user);
// A button that cannot be pressed (drawn flat on the background), and the one primary action (filled accent).
void set_button_disabled(lv_obj_t* b);
void set_button_primary(lv_obj_t* b);
// An icon on a round chip `px` across: tinted with the icon's colour when `lit` (an entity that is on), else
// the quiet hairline colour. Not clickable.
lv_obj_t* icon_chip(lv_obj_t* parent, int px, uint32_t icon, lv_color_t color, bool lit);

// Page builders. `scr` is a fresh, empty screen.
void build_boot(lv_obj_t* scr);  // ui/system_screens.cpp: the startup page
void build_screensaver(lv_obj_t* scr);
void update_screensaver_clock();
// The clock or the photos as built now: redraw their clock lines (the next alarm changed, #94). Nothing on any
// other page.
void refresh_idle_clock();
void build_card_list(lv_obj_t* scr);
// True while the shown card is the home page (a lone cardGrid drawn with the clock).
bool home_shown();
void update_home_clock();
// Keeps the home clock (time and AM/PM) left of panel x, for something drawn beside it.
void home_clock_keep_left_of(int x);
void build_thermo(lv_obj_t* scr);
void thermo_loop(uint32_t now_ms);
// Closes the climate mode screen when another page replaces the thermostat.
void thermo_page_left();
void build_popup_light(lv_obj_t* scr);
void build_popup_shutter(lv_obj_t* scr);
void build_notify(lv_obj_t* scr);
// Voice (ui/voice_overlay.cpp); no-ops without a voice server. Every page's background takes a
// long-press as tap-to-talk; the home page's clock takes a tap, and gets the sleep-sound tile.
void voice_screen_hooks(lv_obj_t* scr);
// The home page's sleep-sound tile goes in `tile` (EU, at the home page's scale `sc`).
void voice_home_hooks(lv_obj_t* scr, lv_obj_t* clock, const Scale& sc, const Rect& tile);
void notify_loop(uint32_t now_ms);
// cardDoorbell (ui/doorbell.cpp): the camera page, its timeout, and its frame buffer freed on leaving.
void build_doorbell(lv_obj_t* scr);
void doorbell_loop(uint32_t now_ms);
void doorbell_page_left();
bool doorbell_shown();
// cardPhoto (ui/photo.cpp): the photo screensaver, its transitions, and its two buffers freed on leaving.
void build_photo(lv_obj_t* scr);
void update_photo_clock();
void photo_loop(uint32_t now_ms);
void photo_page_left();
bool photo_shown();
// cardData (ui/card_data.cpp): the page, its section-by-section updates, and its header clock.
void build_data(lv_obj_t* scr);
bool data_shown();
void data_loop();
void update_data_clock();

}  // namespace ui
