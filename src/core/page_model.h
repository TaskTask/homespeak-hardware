// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Typed models of what the add-on sends for each page. Field positions come from the
// add-on (ha_cards.py, panel_cards.py, libs/panel_cmd.py) and the captured fixtures.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/protocol.h"
#include "core/screen.h"

// An icon field: one NSPanel private-use glyph (mapped to its MDI code point), or plain
// text where the add-on puts a value in the icon slot (e.g. a sensor on a grid).
struct Glyph {
  uint32_t mdi = 0;   // 0 = not a single icon glyph
  std::string text;   // the raw field when mdi == 0
};
Glyph parse_glyph(std::string_view field);

struct NavButton {
  std::string entity;  // empty = no button
  uint32_t icon = 0;
  uint16_t color = 0xFFFF;
};

struct Item {
  std::string type, entity, name, value;  // type as on the wire: light, switch, shutter, text, button, ...
  uint32_t icon = 0;
  std::string icon_text;
  uint16_t color = 0xFFFF;
};

// cardGrid / cardGrid2 / cardEntities.
struct CardList {
  std::string title;
  NavButton prev, next;
  std::vector<Item> items;  // "delete" slots are kept so positions match the wire
};

struct ThermoMode {
  uint32_t icon = 0;
  uint16_t color = 0;
  bool active = false;
  std::string mode;  // hvac mode name sent back with hvac_action
};

struct Thermo {
  std::string title, entity;
  NavButton prev, next;
  std::string current;   // e.g. "66 °F"
  int target = 0;        // tenths of a degree
  int target2 = -1;      // low setpoint (tenths) for heat_cool; -1 = single setpoint
  std::string state;     // e.g. "Off\n(Off)"
  int min = 0, max = 0, step = 5;  // tenths
  std::vector<ThermoMode> modes;   // only the slots the add-on filled
  std::string lbl_current, lbl_state, lbl_action;
  uint32_t unit_icon = 0;
  bool has_detail = false;  // the add-on offers popupThermo (preset/fan/swing modes)
};

struct WeatherSlot {
  std::string entity, name, value;
  uint32_t icon = 0;
  std::string icon_text;
  uint16_t color = 0xFFFF;
};

struct Screensaver {
  std::string time, time_extra, date;
  std::vector<WeatherSlot> weather;  // [0] = current, then forecast slots
  uint32_t status_icon[2] = {0, 0};
  uint16_t status_color[2] = {0xFFFF, 0xFFFF};
};

struct PopupLight {
  std::string entity;
  uint16_t icon_color = 0xFFFF;
  bool on = false;
  int brightness = -1;  // 0..100, -1 = not supported
  int color_temp = -1;  // 0..100, -1 = not supported
  bool color_enabled = false;
  bool effect_enabled = false;
  std::string lbl_color, lbl_color_temp, lbl_brightness;
};

struct PopupShutter {
  std::string entity;
  int position = -1;  // 0..100, -1 = not reported
  std::string pos_text, pos_label;
  uint32_t icon = 0;
  uint32_t icon_up = 0, icon_stop = 0, icon_down = 0;
  bool up_en = false, stop_en = false, down_en = false;
  std::string tilt_label;
  uint32_t tilt_icon[3] = {0, 0, 0};  // open, stop, close
  bool tilt_en[3] = {false, false, false};
  bool tilt = false;  // tilt position supported
  int tilt_pos = -1;
};

struct Notify {
  std::string id, heading, text, b1, b2;
  uint16_t heading_color = 0xFFFF, text_color = 0xFFFF;
  uint32_t timeout_s = 0;
};

// cardData: a read-only data page (stat tiles, status lists, trends, gauges, problems). The add-on
// sends the page's header and section list in entityUpd, each section's items in sectionUpd, and
// sparkline points in trendUpd; only what changed is sent again. See docs/lab-wall-screen.md.
struct DataItem {
  std::string entity;
  uint32_t icon = 0;
  std::string label;   // stats/gauge/trend label, status name, alert title
  std::string value, unit;
  std::string sub;     // stats/gauge sub-line, status detail, alert sub-line, trend first stat
  std::string stat2;   // trend second stat
  std::string state;   // status: up, warn, down, unknown; alerts: critical, serious, warning, note
  int level = -1;      // -1 none, 0 ok, 1 warning, 2 serious, 3 critical
  int permille = -1;   // gauge fill, 0..1000
  bool trend = false;  // stats: has a sparkline
};

struct DataTrend {
  std::string lo, hi;
  std::vector<int16_t> points;  // 0..255, -1 = no data at that point
};

struct DataSection {
  std::string type;  // stats, status, trend, gauge, alerts
  std::string title, summary;
  int columns = 0;   // 0 = automatic
  std::vector<DataItem> items;
  std::vector<DataTrend> trends;  // by item index
  uint32_t rev = 0;  // bumps on any change to this section
};

struct DataPage {
  std::string title;
  NavButton prev, next;
  std::string layout;  // full, top-bottom, columns, columns-60, grid
  int page = -1, pages = 0;
  int problems = 0, problem_level = 0;
  std::string problems_target;  // navigate.<card> holding the problems list
  std::vector<DataSection> sections;
  // A page opened from a button, not in the carousel: it has a way back and no next page. Its way back
  // shows as a tile in the header (carousel pages are swiped and show none).
  bool back_tile() const { return !prev.entity.empty() && next.entity.empty(); }
};

// cardDoorbell: who is at the door. The add-on shows it when the doorbell rings, on panels that announce
// the doorbell capability; the frames come separately (core/doorbell.h). entityUpd~<caption>~<nav>~<timeout s>.
struct Doorbell {
  std::string caption;      // e.g. "Front door"
  uint32_t timeout_s = 30;  // the page closes itself after this (0 = only a tap closes it)
};

// cardPhoto: the photo screensaver (Homespeak). A full-screen photo the server sends as frames (the doorbell's
// `frame` messages), the screen's own clock and date bottom left, and bottom right the weather, when the photo was
// taken and where. Protocol 2 page type 8; on 1.0 (the render tool and the browser preview) its entityUpd is
// entityUpd~<title>~<nav x12>~<transition>~<show>~<weather icon>~<weather color>~<weather value>~<taken>~<place>.
struct Photo {
  int transition = 1;      // 0 cut, 1 dip (the backlight dims and comes back up), 2 cross-fade
  bool show_time = true, show_date = true;
  WeatherSlot weather;     // value: "54°F"; no icon and no value: not shown
  std::string taken;       // "June 2019", or empty
  std::string place;       // "Leavenworth, Washington", or empty
};

struct Dimmode {
  uint8_t dim_pct = 10;
  uint8_t active_pct = 100;
  uint16_t bg = 6371;  // the add-on's "ha-dark"
};

// Everything the panel currently knows, fed by add-on commands plus the panel's own
// navigation into popups (the add-on only answers pageOpenDetail with entityUpdateDetail).
class PanelState {
 public:
  void apply(const Command& c);

  // A tap opened a detail popup (popupLight / popupShutter) for this entity.
  void open_detail(std::string_view page, std::string_view entity);
  // The panel closed a popup locally (before the add-on answers bExit with a page).
  void close_detail();

  const std::string& page() const { return page_; }
  const std::string& card_page() const { return card_page_; }  // the card under a popup
  bool is_popup() const { return page_.rfind("popup", 0) == 0; }
  // True once the current page has the data it needs to be drawn.
  bool ready() const;

  // Bumps on every pageType: a new view of a page, even the same one again (a second doorbell ring).
  uint32_t view() const { return view_; }
  // Bumps on any change that needs the current page redrawn.
  uint32_t revision() const { return rev_; }
  // Bumps when only the clock/date text changes.
  uint32_t clock_revision() const { return clock_rev_; }

  const CardList& list() const { return list_; }
  const Thermo& thermo() const { return thermo_; }
  const Screensaver& screensaver() const { return saver_; }
  const PopupLight& light() const { return light_; }
  const PopupShutter& shutter() const { return shutter_; }
  const Notify& notify() const { return notify_; }
  const DataPage& data() const { return data_; }
  const Doorbell& doorbell() const { return doorbell_; }
  const Photo& photo() const { return photo_; }
  const Dimmode& dimmode() const { return dim_; }
  // The list pages' density and the home page's layout (protocol 2 screen keys 5 and 6; core/screen.h). A change
  // rebuilds the page.
  Density density() const { return density_; }
  HomeLayout home_layout() const { return home_layout_; }
  void set_density(Density d) {
    if (d != density_) {
      density_ = d;
      bump();
    }
  }
  void set_home_layout(HomeLayout l) {
    if (l != home_layout_) {
      home_layout_ = l;
      bump();
    }
  }
  uint32_t timeout_s() const { return timeout_s_; }
  bool has_timeout() const { return has_timeout_; }
  const std::string& detail_entity() const { return detail_entity_; }

 private:
  friend class P2Session;  // protocol 2 (core/p2.h) fills the same models from cached layouts and slot deltas
  void apply_page(const std::string& p);
  void apply_entity_upd(const std::vector<std::string>& f);
  void apply_detail(const std::vector<std::string>& f);
  void apply_data_header(const std::vector<std::string>& f);
  void apply_section(const std::vector<std::string>& f);
  void apply_trend(const std::vector<std::string>& f);
  void bump() { ++rev_; }

  std::string page_;
  std::string card_page_;
  std::string detail_entity_;
  bool card_ready_ = false;
  bool detail_ready_ = false;
  uint32_t rev_ = 0;
  uint32_t view_ = 0;
  uint32_t clock_rev_ = 0;
  CardList list_;
  Thermo thermo_;
  Screensaver saver_;
  PopupLight light_;
  PopupShutter shutter_;
  Notify notify_;
  DataPage data_;
  Doorbell doorbell_;
  Photo photo_;
  uint32_t section_rev_ = 0;
  Dimmode dim_;
  Density density_ = Density::Comfortable;
  HomeLayout home_layout_ = HomeLayout::Classic;
  uint32_t timeout_s_ = 20;
  bool has_timeout_ = false;
};

// Text from the add-on can carry "\r\n" (and fixtures an escaped "\n"); both become '\n'.
std::string normalize_newlines(std::string_view s);
