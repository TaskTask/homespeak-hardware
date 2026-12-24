// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The firmware's own screens, in the Homespeak brand: the boot screen (the startup page, shown until the add-on
// draws one), the setup portal, "finish setup" for a board with Wi-Fi only, and a full-screen message. Sizes are
// P() px (laid out for 800x480, scaled to the panel), since these screens are not on the EU grid.
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "ui/ui_internal.h"

namespace {

BootStatus g_boot;

// The boot screen's live parts; cleared when its screen goes.
struct Stage {
  lv_obj_t* ring = nullptr;  // the circle behind the icon
  lv_obj_t* icon = nullptr;
  lv_obj_t* name = nullptr;
  lv_obj_t* spin = nullptr;  // the arc turning round the active stage
};
std::vector<Stage> g_stages;
std::vector<lv_obj_t*> g_links;  // the lines between stages
lv_obj_t* g_detail = nullptr;
lv_obj_t* g_footer = nullptr;
lv_obj_t* g_version = nullptr;

enum class StageState { Pending, Active, Done };

struct StageDef {
  uint32_t icon;
  const char* name;
  StageState state;
};

std::vector<StageDef> stage_defs(const BootStatus& b) {
  std::vector<StageDef> v;
  v.push_back({mdi::kWifi, "Wi-Fi", b.wifi ? StageState::Done : StageState::Active});
  v.push_back({mdi::kServer, "Server",
               b.mqtt ? StageState::Done : (b.wifi ? StageState::Active : StageState::Pending)});
  if (b.voice >= 0) {
    v.push_back({mdi::kMicrophone, "Voice",
                 b.voice > 0 ? StageState::Done : (b.wifi ? StageState::Active : StageState::Pending)});
  }
  v.push_back({mdi::kHomeAssistant, b.homespeak ? "Pages" : "Home Assistant",
               b.mqtt ? StageState::Active : StageState::Pending});
  return v;
}

std::string detail_text(const BootStatus& b) {
  if (!b.wifi) {
    return b.wifi_ssid.empty() ? std::string("Joining Wi-Fi…") : "Joining Wi-Fi “" + b.wifi_ssid + "”…";
  }
  if (!b.mqtt) return "Connecting to the server…";
  return b.homespeak ? "Waiting for Homespeak to send a page…" : "Waiting for Home Assistant to send a page…";
}

std::string footer_text(const BootStatus& b) {
  std::string s;
  auto add = [&s](const std::string& part) {
    if (part.empty()) return;
    if (!s.empty()) s += "  ·  ";
    s += part;
  };
  if (!b.panel.empty()) {
    add("Panel " + b.panel);
  } else {
    add(b.id);
  }
  add(b.ip);
  add(b.board);
  return s;
}

lv_obj_t* g_boot_scr = nullptr;  // the screen g_stages and the labels belong to

void clear_cb(lv_event_t* e) {
  // A rebuild draws the new boot screen before the old one is deleted: only the current one's deletion clears.
  if (lv_event_get_target(e) != g_boot_scr) return;
  g_boot_scr = nullptr;
  g_stages.clear();
  g_links.clear();
  g_detail = nullptr;
  g_footer = nullptr;
  g_version = nullptr;
}

void style_stage(Stage& s, StageState st) {
  const bool done = st == StageState::Done, active = st == StageState::Active;
  lv_obj_set_style_bg_color(s.ring, done ? theme_accent() : theme_boot_surface(), 0);
  lv_obj_set_style_border_color(s.ring, done ? theme_accent() : (active ? theme_boot_line() : theme_boot_surface()), 0);
  const lv_color_t ic = done ? theme_on_accent() : (active ? theme_accent() : theme_text_faint());
  lv_obj_set_style_text_color(s.icon, ic, 0);
  lv_obj_set_style_text_color(s.name, done || active ? theme_text() : theme_text_faint(), 0);
  if (active) {
    lv_obj_remove_flag(s.spin, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(s.spin, LV_OBJ_FLAG_HIDDEN);
  }
}

void boot_refresh() {
  if (g_detail == nullptr) return;
  const std::vector<StageDef> defs = stage_defs(g_boot);
  bool relayout = defs.size() != g_stages.size();  // voice came or went
  for (size_t k = 0; !relayout && k < defs.size(); ++k) {
    relayout = std::strcmp(lv_label_get_text(g_stages[k].name), defs[k].name) != 0;  // Home Assistant / Pages
  }
  if (relayout) {
    ui::request_rebuild();  // lay the row out again
    return;
  }
  for (size_t k = 0; k < defs.size(); ++k) style_stage(g_stages[k], defs[k].state);
  for (size_t k = 0; k < g_links.size(); ++k) {
    const bool done = defs[k].state == StageState::Done;
    lv_obj_set_style_bg_color(g_links[k], done ? theme_accent() : theme_boot_line(), 0);
  }
  lv_label_set_text(g_detail, detail_text(g_boot).c_str());
  lv_label_set_text(g_footer, footer_text(g_boot).c_str());
  lv_label_set_text(g_version, g_boot.version.c_str());
}

// The mark and wordmark, centred on x, the mark's top at y. Returns the wordmark label.
lv_obj_t* brand_lockup(lv_obj_t* scr, int mark_px, int word_px, int y) {
  lv_obj_t* mark = ui_brand_mark(scr, mark_px);
  lv_obj_align(mark, LV_ALIGN_TOP_MID, 0, y);
  lv_obj_t* word = ui_label(scr, ui_font_brand(word_px), theme_text(), "Homespeak");
  lv_obj_align_to(word, mark, LV_ALIGN_OUT_BOTTOM_MID, 0, P(14));
  return word;
}

// The small lockup for a corner: the mark with the wordmark to its right. Returns the wordmark.
lv_obj_t* brand_corner(lv_obj_t* scr, int x, int y) {
  lv_obj_t* mark = ui_brand_mark(scr, P(44));
  lv_obj_set_pos(mark, x, y);
  lv_obj_t* word = ui_label(scr, ui_font_brand(P(30)), theme_text(), "Homespeak");
  lv_obj_align_to(word, mark, LV_ALIGN_OUT_RIGHT_MID, P(12), -P(1));
  return word;
}

lv_obj_t* fresh_screen() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, theme_boot_bg(), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  return scr;
}

lv_obj_t* version_footer(lv_obj_t* scr, const std::string& version) {
  lv_obj_t* v = ui_label(scr, ui_font(P(15)), theme_text_faint(), version.c_str());
  lv_obj_align(v, LV_ALIGN_BOTTOM_RIGHT, -P(24), -P(18));
  return v;
}

// A numbered step: a small accent disc with the number, a line of text, and an optional larger value under it.
// Returns the bottom y of what it drew.
int step(lv_obj_t* scr, int x, int y, int w, const char* num, const std::string& text, const std::string& value,
         const std::string& value2 = "") {
  lv_obj_t* disc = ui_box(scr, x, y, P(30), P(30));
  lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(disc, theme_accent(), 0);
  lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
  lv_obj_center(ui_label(disc, ui_font_medium(P(17)), theme_on_accent(), num));
  const int tx = x + P(46);
  lv_obj_t* t = ui_label(scr, ui_font(P(20)), theme_text_dim(), text.c_str());
  lv_obj_set_width(t, w - P(46));
  lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(t, tx, y + P(3));
  lv_obj_update_layout(t);
  int bottom = y + P(3) + lv_obj_get_height(t);
  for (const std::string* v : {&value, &value2}) {
    if (v->empty()) continue;
    lv_obj_t* l = ui_label(scr, ui_font_medium(P(28)), theme_text(), v->c_str());
    lv_obj_set_width(l, w - P(46));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(l, tx, bottom + P(4));
    lv_obj_update_layout(l);
    bottom += P(4) + lv_obj_get_height(l);
  }
  return bottom;
}

// A QR code on a white card, with a caption under it, centred in the right-hand column.
void qr_card(lv_obj_t* scr, const std::string& payload, const char* caption) {
  const int qr_px = P(232), pad = P(16);
  lv_obj_t* card = ui_box(scr, 0, 0, qr_px + 2 * pad, qr_px + 2 * pad + P(40));
  lv_obj_set_style_radius(card, P(18), 0);
  lv_obj_set_style_bg_color(card, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_align(card, LV_ALIGN_RIGHT_MID, -P(56), 0);
  lv_obj_t* qr = lv_qrcode_create(card);
  lv_qrcode_set_size(qr, qr_px);
  lv_qrcode_set_dark_color(qr, theme_hex(theme_spec().brand_bottom));
  lv_qrcode_set_light_color(qr, lv_color_white());
  lv_qrcode_update(qr, payload.c_str(), payload.length());
  lv_obj_set_pos(qr, pad, pad);
  lv_obj_t* c = ui_label(card, ui_font_medium(P(17)), theme_hex(theme_spec().brand_bottom), caption);
  lv_obj_align(c, LV_ALIGN_BOTTOM_MID, 0, -P(12));
}

}  // namespace

namespace ui {

void build_boot(lv_obj_t* scr) {
  lv_obj_set_style_bg_color(scr, theme_boot_bg(), 0);
  lv_obj_add_event_cb(scr, clear_cb, LV_EVENT_DELETE, nullptr);
  g_boot_scr = scr;
  g_stages.clear();
  g_links.clear();

  lv_obj_t* word = brand_lockup(scr, P(104), P(54), P(54));
  g_version = ui_label(scr, ui_font(P(16)), theme_text_faint(), "");
  lv_obj_set_width(g_version, kDisplayWidth - P(80));
  lv_obj_set_style_text_align(g_version, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align_to(g_version, word, LV_ALIGN_OUT_BOTTOM_MID, 0, P(4));

  // The stages, a row of rings joined by lines, centred.
  const std::vector<StageDef> defs = stage_defs(g_boot);
  const int n = static_cast<int>(defs.size());
  const int ring = P(56), pitch = P(n > 3 ? 150 : 176), y = P(300);
  const int x0 = (kDisplayWidth - (n - 1) * pitch) / 2;
  for (int k = 0; k + 1 < n; ++k) {
    lv_obj_t* link = ui_box(scr, x0 + k * pitch + ring / 2 + P(10), y + ring / 2 - 1, pitch - ring - P(20), P(3));
    lv_obj_set_style_radius(link, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(link, LV_OPA_COVER, 0);
    g_links.push_back(link);
  }
  for (int k = 0; k < n; ++k) {
    Stage s;
    const int cx = x0 + k * pitch;
    s.ring = ui_box(scr, cx - ring / 2, y, ring, ring);
    lv_obj_set_style_radius(s.ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s.ring, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s.ring, P(2), 0);
    s.icon = ui_icon(s.ring, P(28), defs[k].icon, theme_text_faint());
    lv_obj_center(s.icon);
    s.spin = lv_spinner_create(scr);
    lv_spinner_set_anim_params(s.spin, 1100, 90);
    lv_obj_set_size(s.spin, ring + P(10), ring + P(10));
    lv_obj_set_pos(s.spin, cx - ring / 2 - P(5), y - P(5));
    lv_obj_remove_flag(s.spin, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s.spin, P(3), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s.spin, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s.spin, P(3), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s.spin, theme_accent(), LV_PART_INDICATOR);
    s.name = ui_label(scr, ui_font_medium(P(17)), theme_text_faint(), defs[k].name);
    lv_obj_align_to(s.name, s.ring, LV_ALIGN_OUT_BOTTOM_MID, 0, P(12));
    g_stages.push_back(s);
  }

  g_detail = ui_label(scr, ui_font(P(19)), theme_text_dim(), "");
  lv_obj_set_width(g_detail, kDisplayWidth - P(80));
  lv_obj_set_style_text_align(g_detail, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(g_detail, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_align(g_detail, LV_ALIGN_TOP_MID, 0, y + ring + P(54));

  g_footer = ui_label(scr, ui_font(P(15)), theme_text_faint(), "");
  lv_obj_set_width(g_footer, kDisplayWidth - P(48));
  lv_obj_set_style_text_align(g_footer, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(g_footer, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_align(g_footer, LV_ALIGN_BOTTOM_MID, 0, -P(16));
  boot_refresh();
}

}  // namespace ui

void ui_set_boot_status(const BootStatus& s) {
  const bool same = s.version == g_boot.version && s.board == g_boot.board && s.panel == g_boot.panel &&
                    s.id == g_boot.id && s.homespeak == g_boot.homespeak &&
                    s.wifi_ssid == g_boot.wifi_ssid && s.ip == g_boot.ip && s.wifi == g_boot.wifi &&
                    s.mqtt == g_boot.mqtt && s.voice == g_boot.voice;
  if (same) return;
  g_boot = s;
  boot_refresh();
}

void ui_show_setup_portal(const std::string& ssid, const std::string& pass, const std::string& version) {
  lv_obj_t* scr = fresh_screen();
  const int x = P(56), w = P(396);
  brand_corner(scr, x, P(40));
  lv_obj_t* title = ui_label(scr, ui_font_medium(P(34)), theme_text(), "Set up this screen");
  lv_obj_set_pos(title, x, P(112));
  int y = step(scr, x, P(178), w, "1", "Join this Wi-Fi network", ssid, "Password  " + pass);
  step(scr, x, y + P(22), w, "2", "The setup page opens. If it does not, go to http://192.168.4.1/", "");
  qr_card(scr, "WIFI:S:" + ssid + ";T:WPA;P:" + pass + ";;", "Scan to join");
  lv_obj_t* v = version_footer(scr, version);
  lv_obj_align(v, LV_ALIGN_BOTTOM_LEFT, x, -P(18));
}

void ui_show_finish_setup(const std::string& ssid, const std::string& ip, const std::string& version) {
  lv_obj_t* scr = fresh_screen();
  const int x = P(56);
  if (ip.empty()) {
    // Joining: the mark, a turning arc and the network's name, centred.
    lv_obj_t* word = brand_lockup(scr, P(96), P(48), P(60));
    lv_obj_t* spin = lv_spinner_create(scr);
    lv_spinner_set_anim_params(spin, 1100, 90);
    lv_obj_set_size(spin, P(44), P(44));
    lv_obj_align_to(spin, word, LV_ALIGN_OUT_BOTTOM_MID, 0, P(40));
    lv_obj_set_style_arc_width(spin, P(4), LV_PART_MAIN);
    lv_obj_set_style_arc_color(spin, theme_boot_line(), LV_PART_MAIN);
    lv_obj_set_style_arc_width(spin, P(4), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spin, theme_accent(), LV_PART_INDICATOR);
    const std::string joining = "Joining Wi-Fi “" + ssid + "”…";
    lv_obj_t* t = ui_label(scr, ui_font_medium(P(26)), theme_text(), joining.c_str());
    lv_obj_align_to(t, spin, LV_ALIGN_OUT_BOTTOM_MID, 0, P(22));
    lv_obj_t* h = ui_label(scr, ui_font(P(18)), theme_text_dim(),
                           "Wrong network or password? Hold BOOT while powering on for 3 s\n"
                           "to erase the settings and start over.");
    lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(h, t, LV_ALIGN_OUT_BOTTOM_MID, 0, P(18));
    version_footer(scr, version);
    return;
  }
  const int w = P(396);
  brand_corner(scr, x, P(40));
  lv_obj_t* title = ui_label(scr, ui_font_medium(P(34)), theme_text(), "Finish setup");
  lv_obj_set_pos(title, x, P(112));
  const std::string url = "http://" + ip + "/";
  int y = step(scr, x, P(178), w, "1", "Open the settings page", url);
  y = step(scr, x, y + P(20), w, "2", "Log in as admin with the password you set in the setup portal", "");
  step(scr, x, y + P(20), w, "3", "Add the MQTT host and panel name (and voice, if you like)", "");
  qr_card(scr, url, "Scan to open");
  lv_obj_t* v = version_footer(scr, version);
  lv_obj_align(v, LV_ALIGN_BOTTOM_LEFT, x, -P(18));
}

void ui_show_message(const std::string& title, const std::string& detail) {
  lv_obj_t* scr = fresh_screen();
  lv_obj_t* mark = ui_brand_mark(scr, P(88));
  lv_obj_align(mark, LV_ALIGN_CENTER, 0, -P(70));
  lv_obj_t* t = ui_label(scr, ui_font_medium(P(30)), theme_text(), title.c_str());
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align_to(t, mark, LV_ALIGN_OUT_BOTTOM_MID, 0, P(28));
  if (!detail.empty()) {
    lv_obj_t* d = ui_label(scr, ui_font(P(19)), theme_text_dim(), detail.c_str());
    lv_obj_set_style_text_align(d, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(d, t, LV_ALIGN_OUT_BOTTOM_MID, 0, P(12));
  }
}

namespace {

void (*g_pair_button)() = nullptr;

void pair_button_cb(lv_event_t*) {
  if (g_pair_button != nullptr) g_pair_button();
}

// A turning arc, centred under `above`.
lv_obj_t* spinner_under(lv_obj_t* scr, lv_obj_t* above, int gap) {
  lv_obj_t* spin = lv_spinner_create(scr);
  lv_spinner_set_anim_params(spin, 1100, 90);
  lv_obj_set_size(spin, P(44), P(44));
  lv_obj_align_to(spin, above, LV_ALIGN_OUT_BOTTOM_MID, 0, gap);
  lv_obj_set_style_arc_width(spin, P(4), LV_PART_MAIN);
  lv_obj_set_style_arc_color(spin, theme_boot_line(), LV_PART_MAIN);
  lv_obj_set_style_arc_width(spin, P(4), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spin, theme_accent(), LV_PART_INDICATOR);
  lv_obj_remove_flag(spin, LV_OBJ_FLAG_CLICKABLE);
  return spin;
}

lv_obj_t* centred_text(lv_obj_t* scr, const lv_font_t* font, lv_color_t color, const std::string& text) {
  lv_obj_t* t = ui_label(scr, font, color, text.c_str());
  lv_obj_set_width(t, kDisplayWidth - P(96));
  lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  return t;
}

}  // namespace

void ui_show_pair_search(const std::string& server, const std::string& ip, const std::string& version) {
  lv_obj_t* scr = fresh_screen();
  g_pair_button = nullptr;
  lv_obj_t* word = brand_lockup(scr, P(96), P(48), P(52));
  lv_obj_t* spin = spinner_under(scr, word, P(36));
  const std::string what = server.empty() ? std::string("Looking for Homespeak on this network…")
                                          : "Connecting to Homespeak at " + server + "…";
  lv_obj_t* t = centred_text(scr, ui_font_medium(P(26)), theme_text(), what);
  lv_obj_align_to(t, spin, LV_ALIGN_OUT_BOTTOM_MID, 0, P(22));
  std::string hint;
#if defined(NS_LINUX)
  // The Pi app (src/linux) has no settings page: the network is the Pi's, and a typed server goes in server.conf.
  if (ip.empty()) {
    hint = "Waiting for the network…";
  } else if (server.empty()) {
    hint = "Not found? Put Homespeak's address in server.conf (docs/linux.md). This screen is at " + ip + ".";
  } else {
    hint = "This screen is at " + ip + ".";
  }
#else
  if (ip.empty()) {
    hint = "Joining Wi-Fi…";
  } else if (server.empty()) {
    hint = "Not found? Open http://" + ip + "/ (user admin) and type Homespeak's address under Advanced.";
  } else {
    hint = "Settings: http://" + ip + "/ (user admin)";
  }
#endif
  lv_obj_t* h = centred_text(scr, ui_font(P(18)), theme_text_dim(), hint);
  lv_obj_align_to(h, t, LV_ALIGN_OUT_BOTTOM_MID, 0, P(16));
  version_footer(scr, version);
}

void ui_show_pair_code(const std::string& code, const std::string& pin, const std::string& server,
                       const std::string& device_id, const std::string& version) {
  lv_obj_t* scr = fresh_screen();
  g_pair_button = nullptr;
  const int x = P(56), w = P(396);
  brand_corner(scr, x, P(40));
  lv_obj_t* title = ui_label(scr, ui_font_medium(P(34)), theme_text(), "Pair with Homespeak");
  lv_obj_set_pos(title, x, P(112));
  int y = step(scr, x, P(178), w, "1", "On the Devices page of " + server + ", find the request from", device_id);
  step(scr, x, y + P(20), w, "2",
       "Approve it only if the code and the server pin there match the ones here", "");

  // The code and the pin, on a card in the right-hand column.
  const int cw = P(288), ch = P(300);
  lv_obj_t* card = ui_box(scr, 0, 0, cw, ch);
  lv_obj_set_style_radius(card, P(18), 0);
  lv_obj_set_style_bg_color(card, theme_boot_surface(), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_align(card, LV_ALIGN_RIGHT_MID, -P(56), P(10));
  lv_obj_t* cl = ui_label(card, ui_font_medium(P(17)), theme_text_dim(), "Code");
  lv_obj_align(cl, LV_ALIGN_TOP_MID, 0, P(22));
  const std::string shown = code.size() == 6 ? code.substr(0, 3) + " " + code.substr(3) : code;
  lv_obj_t* c = ui_label(card, ui_font_medium(P(60)), theme_accent(), shown.c_str());
  lv_obj_align_to(c, cl, LV_ALIGN_OUT_BOTTOM_MID, 0, P(6));
  lv_obj_t* pl = ui_label(card, ui_font_medium(P(17)), theme_text_dim(), "Server pin");
  lv_obj_align_to(pl, c, LV_ALIGN_OUT_BOTTOM_MID, 0, P(26));
  lv_obj_t* pv = ui_label(card, ui_font_medium(P(26)), theme_text(), pin.c_str());
  lv_obj_align_to(pv, pl, LV_ALIGN_OUT_BOTTOM_MID, 0, P(8));
  lv_obj_t* e = ui_label(card, ui_font(P(15)), theme_text_faint(), "The request lasts 10 minutes");
  lv_obj_align(e, LV_ALIGN_BOTTOM_MID, 0, -P(18));
  lv_obj_t* v = version_footer(scr, version);
  lv_obj_align(v, LV_ALIGN_BOTTOM_LEFT, x, -P(18));
}

void ui_show_pair_problem(const std::string& title, const std::string& detail, const std::string& button,
                          void (*on_button)(), const std::string& version) {
  lv_obj_t* scr = fresh_screen();
  g_pair_button = on_button;
  lv_obj_t* mark = ui_brand_mark(scr, P(72));
  lv_obj_align(mark, LV_ALIGN_TOP_MID, 0, P(48));
  lv_obj_t* t = centred_text(scr, ui_font_medium(P(30)), theme_text(), title);
  lv_obj_align_to(t, mark, LV_ALIGN_OUT_BOTTOM_MID, 0, P(24));
  lv_obj_t* d = centred_text(scr, ui_font(P(19)), theme_text_dim(), detail);
  lv_obj_align_to(d, t, LV_ALIGN_OUT_BOTTOM_MID, 0, P(14));
  if (!button.empty()) {
    lv_obj_t* b = ui::make_button(scr, 0, 0, P(260), P(64), pair_button_cb, nullptr);
    ui::set_button_primary(b);
    lv_obj_t* bl = ui_label(b, ui_font_medium(P(22)), theme_on_accent(), button.c_str());
    lv_obj_center(bl);
    lv_obj_align(b, LV_ALIGN_BOTTOM_MID, 0, -P(56));
  }
  version_footer(scr, version);
}
