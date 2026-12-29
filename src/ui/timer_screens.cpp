// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
//
// The built-in timer screens (Homespeak docs/ux/2026-12-20-screen-builtins.md, D103 to D105), drawn on LVGL's top
// layer over whatever page is up, from core/timer_views:
//
//   - header chips: one per running timer (name and time left), one per ring anywhere in the house, one per missed
//     ring; a tap opens the timer (never cancels it), shows the ring, or clears the missed chip;
//   - the timer view: one timer in a ring that empties, cards for two to four, rows for more; +1 min and Cancel
//     (a second tap within 3 s); Minimise (or a swipe down) gives back what was under it;
//   - the ringing view: a takeover. A timer shows its name and 0:00 with Stop and +1 min; an alarm its time with
//     Snooze 9 min and Stop; another device's ring only Stop; several rings one row each and Stop all.
#include "ui/timer_screens.h"

#include <ctime>
#include <deque>
#include <vector>

#include "core/protocol.h"
#include "core/alert_views.h"
#include "core/timer_views.h"
#include "ui/ui_internal.h"

namespace {

namespace icon {
constexpr uint32_t kTimer = 0xF051B;        // timer-outline
constexpr uint32_t kAlarm = 0xF0020;        // alarm
constexpr uint32_t kSnooze = 0xF068E;       // alarm-snooze
constexpr uint32_t kBellRing = 0xF009E;     // bell-ring
constexpr uint32_t kChevronDown = 0xF0140;  // chevron-down
constexpr uint32_t kStop = 0xF04DB;         // stop
constexpr uint32_t kTimerOff = 0xF051E;     // timer-off-outline
constexpr uint32_t kAlert = 0xF0026;        // alert: an urgent or normal alert with no icon of its own
constexpr uint32_t kInfo = 0xF02FC;         // information: an info alert's
constexpr uint32_t kCheck = 0xF012C;        // check: Got it
}  // namespace icon

VoiceState* g_vs = nullptr;
TimerSend g_send = nullptr;
TimerViews g_tv;
AlertViews g_av;
bool g_dark = false;
uint32_t g_now = 0;  // the last render's clock: what the taps go by

lv_obj_t* g_chips = nullptr;  // the header chip row (top layer)
lv_obj_t* g_view = nullptr;   // the timer or ringing view (top layer, full screen)
std::string g_chips_sig, g_view_sig;
int g_band_px = 0;  // the chip band's height while it holds chips (timer_ui_band_px)
TimerScreen g_shown = TimerScreen::None;
std::string g_alarm_shown;  // the next alarm as last drawn on the clock and the photos
bool g_view_link = false, g_view_sent = false;  // `view{timers, on}` as last sent on this link
std::string g_alert_id;  // the alert full screen, when g_shown is Alert
lv_obj_t* g_banner = nullptr;  // a banner alert's strip (top layer, over the page; #185)
std::string g_banner_id, g_banner_sig;

// Labels whose text is a time left, refreshed each second.
struct Live {
  lv_obj_t* label;
  std::string id;
};
std::vector<Live> g_live_chips, g_live_view;
std::vector<std::pair<lv_obj_t*, std::string>> g_arcs;  // timer id -> the arc that empties
// Event user data (a timer's id), alive until its objects are rebuilt. A deque: push_back never moves the strings
// already in it, so the pointers the buttons hold stay good (a vector's would move with a short string's buffer).
std::deque<std::string> g_chip_ids;
std::deque<std::string> g_view_ids;

// Requests go over the link even from a screen with no voice of its own: any screen can stop any ring.
void send(const std::string& m) {
  if (g_send != nullptr && g_vs != nullptr && g_vs->link_up()) g_send(m);
}

const char* keep_id(std::deque<std::string>& ids, const std::string& id) {
  ids.push_back(id);
  return ids.back().c_str();
}

std::string cap(std::string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
  return s;
}

// What a timer is called on the screen: "Pasta" (its label), else "5 minute timer".
std::string short_name(const std::string& label, const std::string& name) {
  return cap(!label.empty() ? label : (!name.empty() ? name : std::string("Timer")));
}

const VoiceTimer* find_timer(const std::string& id) {
  for (const auto& t : g_vs->timers()) {
    if (t.id == id) return &t;
  }
  return nullptr;
}

double left_s(const VoiceTimer& t, uint32_t now) { return g_vs->remaining_s(t.ends_at, now); }

// "10 min", "1 hr 30 min", "45 s": a timer's length.
std::string length_words(double s) {
  const long n = static_cast<long>(s + 0.5);
  if (n < 60) return std::to_string(n) + " s";
  const long h = n / 3600, m = (n % 3600) / 60;
  if (h == 0) return std::to_string(m) + " min";
  return std::to_string(h) + " hr" + (m ? " " + std::to_string(m) + " min" : "");
}

// The local time of a server-clock instant ("4:56"), or "" before SNTP.
std::string local_hm(double server_epoch) {
  const time_t t = static_cast<time_t>(server_epoch);
  if (t <= 1700000000) return "";
  std::tm tm{};
  localtime_r(&t, &tm);
  char buf[16];
  snprintf(buf, sizeof(buf), "%d:%02d", tm.tm_hour % 12 == 0 ? 12 : tm.tm_hour % 12, tm.tm_min);
  return buf;
}

// The next alarm within 12 hours, "6:30 AM", or "" (#94).
std::string next_alarm_text(uint32_t now) {
  if (g_vs == nullptr) return "";
  const VoiceTimer* a = TimerViews::next_alarm(*g_vs, now);
  if (a == nullptr) return "";
  return !a->clock.empty() ? a->clock : local_hm(a->ends_at);
}

lv_obj_t* text(lv_obj_t* parent, const lv_font_t* f, lv_color_t c, const std::string& t) {
  return ui_label(parent, f, c, t.c_str());
}

lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h, uint32_t ic, const char* word, bool primary,
                 lv_event_cb_t cb, const void* user, int font_eu = type::kBody) {
  lv_obj_t* b = ui::make_button(parent, x, y, w, h, cb, user);
  if (primary) ui::set_button_primary(b);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(b, S(6), 0);
  const lv_color_t fg = primary ? theme_on_accent() : theme_text();
  if (ic != 0) ui_icon(b, S(font_eu + 4), ic, fg);
  if (word != nullptr) text(b, ui_font_medium(S(font_eu)), fg, word);
  return b;
}

lv_obj_t* arc(lv_obj_t* parent, int d, int permille, lv_color_t ind) {
  lv_obj_t* a = lv_arc_create(parent);
  lv_obj_set_size(a, d, d);
  lv_arc_set_rotation(a, 270);
  lv_arc_set_bg_angles(a, 0, 360);
  lv_arc_set_range(a, 0, 1000);
  lv_arc_set_value(a, permille);
  lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(a, S(10), LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, S(10), LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, theme_line(), LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, ind, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
  return a;
}

int permille_left(const VoiceTimer& t, uint32_t now) {
  if (t.duration_s <= 0) return 0;
  const double f = left_s(t, now) / t.duration_s;
  return static_cast<int>((f < 0 ? 0 : f > 1 ? 1 : f) * 1000);
}

// ---- events ----
void chip_timer_cb(lv_event_t* e) {
  g_tv.open(static_cast<const char*>(lv_event_get_user_data(e)), g_now);
  g_view_sig.clear();
}
void chip_rings_cb(lv_event_t*) {
  g_tv.open_rings(g_now);
  g_view_sig.clear();
}
void chip_missed_cb(lv_event_t* e) {
  g_tv.dismiss_missed(static_cast<const char*>(lv_event_get_user_data(e)));
  g_chips_sig.clear();
}
void minimise_cb(lv_event_t*) {
  const bool idle = ui::state().page() == "screensaver" || ui::state().page() == "cardPhoto";
  g_tv.minimise(g_now);
  // Over the clock or the photos, Minimise is the screensaver's tap: it leaves for the pages.
  if (idle) ui::send(ev_button("screensaver", "bExit", "1"));
  g_view_sig.clear();
}
void gesture_cb(lv_event_t* e) {
  lv_indev_t* in = lv_indev_active();
  if (in != nullptr && lv_indev_get_gesture_dir(in) == LV_DIR_BOTTOM && g_shown == TimerScreen::Timers) minimise_cb(e);
}
void view_touch_cb(lv_event_t*) {
  g_tv.touch(g_now);
  g_av.touch(g_now);
}
void chip_alert_cb(lv_event_t* e) {
  g_av.open(static_cast<const char*>(lv_event_get_user_data(e)), g_now);
  g_view_sig.clear();
}
void got_it_cb(lv_event_t* e) {
  const std::string id = static_cast<const char*>(lv_event_get_user_data(e));
  send(voice_msg_notice_ack(id));
  g_vs->drop_notice(id);  // gone here at once; the server takes it down on every other screen
  g_view_sig.clear();
}
void alert_minimise_cb(lv_event_t*) {
  g_av.minimise();
  g_view_sig.clear();
}
void card_open_cb(lv_event_t* e) {
  g_tv.open(static_cast<const char*>(lv_event_get_user_data(e)), g_now);
  g_view_sig.clear();
}
void extend_cb(lv_event_t* e) {
  g_tv.touch(g_now);
  send(voice_msg_timer_extend(static_cast<const char*>(lv_event_get_user_data(e)), 60));
}
void cancel_cb(lv_event_t* e) {
  const std::string id = static_cast<const char*>(lv_event_get_user_data(e));
  if (g_tv.cancel_tap(id, g_now)) send(voice_msg_timer_cancel(id));
  g_view_sig.clear();  // the × turns into "Tap again" (or back)
}
void stop_cb(lv_event_t* e) { send(voice_msg_timer_stop({static_cast<const char*>(lv_event_get_user_data(e))})); }
void stop_all_cb(lv_event_t*) {
  std::vector<std::string> ids;
  for (const auto& r : TimerViews::rings(*g_vs)) ids.push_back(r.id);
  send(voice_msg_timer_stop(ids));
}
void snooze_cb(lv_event_t*) { send(voice_msg("timer.snooze")); }

// ---- alerts ----
lv_color_t severity_color(const VoiceNotice& n) {
  return n.urgent() ? theme_bad() : n.info() ? theme_text_dim() : theme_warn();
}

uint32_t alert_icon(const VoiceNotice& n) {
  const uint32_t cp = voice_icon_cp(n.icon);
  return cp != 0 ? cp : n.info() ? icon::kInfo : icon::kAlert;
}

std::string upper(std::string s) {
  for (char& c : s) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return s;
}

// ---- chips ----
int max_chips() { return kDisplayWidth >= 1024 ? 4 : 3; }

lv_obj_t* chip(uint32_t ic, lv_color_t ic_color, const std::string& name, bool ringing, bool dim, lv_event_cb_t cb,
               const void* user) {
  lv_obj_t* p = lv_obj_create(g_chips);
  lv_obj_remove_style_all(p);
  lv_obj_set_size(p, LV_SIZE_CONTENT, S(28));
  lv_obj_set_style_radius(p, S(14), 0);
  lv_obj_set_style_bg_color(p, ringing ? theme_accent() : theme_surface(), 0);
  lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(p, ringing ? theme_accent() : theme_line(), 0);
  lv_obj_set_style_border_width(p, 1, 0);
  lv_obj_set_style_pad_hor(p, S(10), 0);
  lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(p, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(p, S(5), 0);
  lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(p, cb, LV_EVENT_SHORT_CLICKED, const_cast<void*>(user));
  const lv_color_t fg = ringing ? theme_on_accent() : dim ? theme_text_faint() : theme_text_dim();
  ui_icon(p, S(17), ic, ringing ? fg : ic_color);
  const lv_font_t* f = ui_font(S(15));
  lv_obj_t* l = text(p, f, fg, name);
  // One line: a long name ends in "..." (DOTS needs a set width, not a content width with a maximum).
  lv_point_t sz;
  lv_text_get_size(&sz, name.c_str(), f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(l, sz.x < S(150) ? sz.x + 1 : S(150));
  return p;
}

lv_obj_t* chip_time(lv_obj_t* c, const std::string& id) {
  lv_obj_t* t = text(c, ui_font_medium(S(16)), theme_text(), "");
  g_live_chips.push_back({t, id});
  return t;
}

ChipOrder g_chip_order;

void rebuild_chips(const std::vector<ShownRing>& rings, uint32_t now) {
  lv_obj_clean(g_chips);
  g_chip_ids.clear();
  g_live_chips.clear();
  // Every chip by its key (a timer's or ring's id, "n:" an alert's, "m:" a missed ring's), in the order they came.
  const auto run = TimerViews::running(*g_vs);
  const auto& missed = g_tv.missed();
  const auto alerts = AlertViews::chips(*g_vs, now, nullptr);
  std::vector<std::string> keys;
  for (const auto& r : rings) keys.push_back(r.id);
  for (const VoiceNotice* a : alerts) keys.push_back("n:" + a->id);
  for (const VoiceTimer* t : run) keys.push_back(t->id);
  for (const auto& m : missed) keys.push_back("m:" + m.id);
  const std::vector<std::string>& order = g_chip_order.order(keys);
  const int room = max_chips();
  const int total = static_cast<int>(order.size());
  const int shown = total > room ? room - 1 : total;  // the last place becomes "+N"
  for (int k = 0; k < shown; ++k) {
    const std::string& key = order[static_cast<size_t>(k)];
    bool done = false;
    for (const auto& r : rings) {
      if (done || r.id != key) continue;
      std::string nm = short_name(r.label, r.name) + (r.own || r.room.empty() ? "" : " \xC2\xB7 " + r.room);
      chip(icon::kBellRing, theme_accent(), nm, true, false, chip_rings_cb, nullptr);
      done = true;
    }
    for (const VoiceNotice* a : alerts) {
      if (done || "n:" + a->id != key) continue;
      chip(alert_icon(*a), severity_color(*a), a->title, false, false, chip_alert_cb, keep_id(g_chip_ids, a->id));
      done = true;
    }
    for (const VoiceTimer* t : run) {
      if (done || t->id != key) continue;
      lv_obj_t* c = chip(icon::kTimer, theme_accent(), short_name(t->label, t->name), false, false, chip_timer_cb,
                         keep_id(g_chip_ids, t->id));
      chip_time(c, t->id);
      done = true;
    }
    for (const auto& m : missed) {
      if (done || "m:" + m.id != key) continue;
      std::string at = local_hm(m.ended_at);
      chip(icon::kTimerOff, theme_text_faint(), short_name("", m.name) + " done" + (at.empty() ? "" : " " + at), false,
           true, chip_missed_cb, keep_id(g_chip_ids, m.id));
      done = true;
    }
  }
  if (total > shown) {
    chip(icon::kTimer, theme_accent(), "+" + std::to_string(total - shown), false, false, chip_timer_cb,
         keep_id(g_chip_ids, ""));
  }
}

std::string chips_signature(const std::vector<ShownRing>& rings, uint32_t now) {
  std::string s;
  for (const auto& r : rings) s += "r" + r.id + r.room;
  for (const VoiceNotice* a : AlertViews::chips(*g_vs, now, nullptr)) s += "n" + a->id + a->severity + a->title;
  for (const VoiceTimer* t : TimerViews::running(*g_vs)) s += "t" + t->id + t->label + t->name;
  for (const auto& m : g_tv.missed()) s += "m" + m.id;
  return s;
}

// ---- the timer view ----
lv_obj_t* new_view(lv_color_t bg) {
  lv_obj_t* l = ui_box(lv_layer_top(), 0, 0, kDisplayWidth, kDisplayHeight);
  lv_obj_set_style_bg_color(l, bg, 0);
  lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
  lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);  // nothing under it takes taps
  lv_obj_remove_flag(l, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(l, view_touch_cb, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(l, gesture_cb, LV_EVENT_GESTURE, nullptr);
  return l;
}

void chrome(lv_obj_t* l, bool minimise) {
  if (minimise) {
    lv_obj_t* b = ui::make_button(l, kSideMargin - S(8), S(8), S(52), S(44), minimise_cb, nullptr);
    lv_obj_center(ui_icon(b, S(28), icon::kChevronDown, theme_text()));
  }
  lv_obj_t* c = text(l, ui_font(S(type::kLabel)), theme_text_dim(), ui::state().screensaver().time);
  lv_obj_align(c, LV_ALIGN_TOP_RIGHT, -kSideMargin, S(18));
}

lv_obj_t* live(lv_obj_t* parent, const lv_font_t* f, const std::string& id) {
  lv_obj_t* t = text(parent, f, theme_text(), "");
  g_live_view.push_back({t, id});
  return t;
}

void cancel_button(lv_obj_t* parent, int x, int y, int w, int h, const VoiceTimer& t, bool word, uint32_t now) {
  const bool armed = g_tv.armed(now) == t.id;
  lv_obj_t* b = button(parent, x, y, w, h, armed ? 0 : mdi::kClose, armed ? "Tap again" : (word ? "Cancel" : nullptr),
                       false, cancel_cb, keep_id(g_view_ids, t.id), word ? type::kBody : type::kLabel);
  if (armed) {
    lv_obj_set_style_bg_color(b, theme_bad(), 0);
    lv_obj_set_style_border_color(b, theme_bad(), 0);
  }
}

void one_timer(lv_obj_t* l, const VoiceTimer& t, uint32_t now) {
  const int d = S(222);
  lv_obj_t* a = arc(l, d, permille_left(t, now), theme_accent());
  lv_obj_align(a, LV_ALIGN_TOP_MID, 0, S(16));
  g_arcs.push_back({a, t.id});
  lv_obj_t* name = text(l, ui_font(S(type::kLabel)), theme_text_dim(), short_name(t.label, t.name));
  lv_obj_align_to(name, a, LV_ALIGN_CENTER, 0, -S(50));
  lv_obj_t* left = live(l, ui_font_medium(S(type::kHero)), t.id);
  lv_label_set_text(left, voice_format_remaining(left_s(t, now)).c_str());
  lv_obj_align_to(left, a, LV_ALIGN_CENTER, 0, S(4));
  lv_obj_set_style_text_align(left, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_t* of = text(l, ui_font(S(type::kCaption)), theme_text_faint(), "of " + length_words(t.duration_s));
  lv_obj_align_to(of, a, LV_ALIGN_CENTER, 0, S(54));
  const int y = S(254), w = S(150), h = S(52);
  button(l, kDisplayWidth / 2 - w - S(8), y, w, h, mdi::kPlus, "1 min", false, extend_cb, keep_id(g_view_ids, t.id));
  cancel_button(l, kDisplayWidth / 2 + S(8), y, w, h, t, true, now);
}

void timer_cards(lv_obj_t* l, const std::vector<const VoiceTimer*>& run, uint32_t now) {
  lv_obj_t* title = text(l, ui_font_medium(S(type::kTitle)), theme_text(), "Timers");
  lv_obj_set_pos(title, kSideMargin + S(56), S(18));
  const int n = static_cast<int>(run.size());
  const int gap = S(12);
  const int w = (S(456) - gap * (n - 1)) / n;
  const int h = S(212);
  int x = X(12);
  for (const VoiceTimer* t : run) {
    lv_obj_t* k = ui_surface(l, x, S(68), w, h, S(radius::kTile));
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, card_open_cb, LV_EVENT_SHORT_CLICKED, const_cast<char*>(keep_id(g_view_ids, t->id)));
    lv_obj_t* ic = ui_icon(k, S(20), icon::kTimer, theme_accent());
    lv_obj_set_pos(ic, S(12), S(12));
    lv_obj_t* nm = text(k, ui_font(S(type::kLabel)), theme_text_dim(), short_name(t->label, t->name));
    lv_obj_set_pos(nm, S(38), S(12));
    lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(nm, w - S(50), lv_font_get_line_height(ui_font(S(type::kLabel))));  // one line
    lv_obj_t* left = live(k, ui_font_medium(S(n >= 4 ? 36 : 46)), t->id);
    lv_label_set_text(left, voice_format_remaining(left_s(*t, now)).c_str());
    lv_obj_set_pos(left, S(12), S(44));
    lv_obj_t* bar = lv_bar_create(k);
    lv_obj_set_size(bar, w - S(24), S(6));
    lv_obj_set_pos(bar, S(12), S(n >= 4 ? 96 : 108));
    lv_bar_set_range(bar, 0, 1000);
    lv_bar_set_value(bar, permille_left(*t, now), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, theme_line(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, theme_accent(), LV_PART_INDICATOR);
    g_arcs.push_back({bar, t->id});
    lv_obj_t* of = text(k, ui_font(S(type::kCaption)), theme_text_faint(), "of " + length_words(t->duration_s));
    lv_obj_set_pos(of, S(12), S(n >= 4 ? 108 : 122));
    const int bw = (w - S(24) - S(8)) / 2;
    button(k, S(12), h - S(56), bw, S(44), mdi::kPlus, "1", false, extend_cb, keep_id(g_view_ids, t->id), type::kLabel);
    cancel_button(k, S(12) + bw + S(8), h - S(56), bw, S(44), *t, false, now);
    x += w + gap;
  }
}

void timer_rows(lv_obj_t* l, const std::vector<const VoiceTimer*>& run, uint32_t now) {
  lv_obj_t* title = text(l, ui_font_medium(S(type::kTitle)), theme_text(), "Timers");
  lv_obj_set_pos(title, kSideMargin + S(56), S(18));
  lv_obj_t* list = ui_box(l, X(12), S(64), S(456), S(320 - 72));
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, S(8), 0);
  for (const VoiceTimer* t : run) {
    lv_obj_t* row = ui_surface(list, 0, 0, S(456), S(56), S(radius::kTile));
    lv_obj_t* nm = text(row, ui_font(S(type::kBody)), theme_text_dim(), short_name(t->label, t->name));
    lv_obj_align(nm, LV_ALIGN_LEFT_MID, S(14), 0);
    lv_obj_t* left = live(row, ui_font_medium(S(28)), t->id);
    lv_label_set_text(left, voice_format_remaining(left_s(*t, now)).c_str());
    lv_obj_align(left, LV_ALIGN_LEFT_MID, S(200), 0);
    button(row, S(456 - 124), S(6), S(56), S(44), mdi::kPlus, "1", false, extend_cb, keep_id(g_view_ids, t->id), type::kLabel);
    cancel_button(row, S(456 - 62), S(6), S(56), S(44), *t, false, now);
  }
}

void build_timers(uint32_t now) {
  g_view = new_view(theme_bg());
  chrome(g_view, true);
  const auto run = TimerViews::running(*g_vs);
  const std::string f = g_tv.focus(now);
  const VoiceTimer* focus = f.empty() ? nullptr : find_timer(f);
  if (focus != nullptr || run.size() == 1) {
    one_timer(g_view, focus != nullptr ? *focus : *run[0], now);
  } else if (run.size() <= 4) {
    timer_cards(g_view, run, now);
  } else {
    timer_rows(g_view, run, now);
  }
}

// ---- the ringing view ----
void one_ring(lv_obj_t* l, const ShownRing& r) {
  if (r.alarm()) {
    lv_obj_t* row = ui_box(l, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, S(8), 0);
    ui_icon(row, S(26), icon::kAlarm, theme_accent());
    text(row, ui_font_medium(S(type::kTitle)), theme_accent(), short_name(r.label, r.name));
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, S(22));
    const std::string clock = !r.clock.empty() ? r.clock : local_hm(r.ends_at);
    lv_obj_t* t = text(l, ui_font(S(type::kDisplay)), theme_text(), clock);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, S(56));
    if (!r.own && !r.room.empty()) {
      lv_obj_t* sub = text(l, ui_font(S(type::kLabel)), theme_text_dim(), "Ringing in " + r.room);
      lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, S(184));
    }
    const int y = S(234), h = S(64);
    if (r.own) {
      button(l, X(12), y, S(272), h, icon::kSnooze, "Snooze 9 min", true, snooze_cb, nullptr, type::kTitle);
      button(l, X(12) + S(284), y, S(172), h, 0, "Stop", false, stop_cb, keep_id(g_view_ids, r.id), type::kTitle);
    } else {
      button(l, kDisplayWidth / 2 - S(120), y, S(240), h, icon::kStop, "Stop", true, stop_cb, keep_id(g_view_ids, r.id),
             type::kTitle);
    }
    return;
  }
  const int d = S(206);
  lv_obj_t* a = arc(l, d, 1000, theme_accent());
  lv_obj_align(a, LV_ALIGN_TOP_MID, 0, S(16));
  lv_obj_t* name = text(l, ui_font_medium(S(type::kLabel)), theme_accent(), short_name(r.label, r.name));
  lv_obj_align_to(name, a, LV_ALIGN_CENTER, 0, -S(46));
  lv_obj_t* t = text(l, ui_font_medium(S(64)), theme_text(), "0:00");  // the ended timer: no count-up (D104)
  lv_obj_align_to(t, a, LV_ALIGN_CENTER, 0, S(6));
  std::string sub = r.duration_s > 0 ? length_words(r.duration_s) + " timer is done" : "Done";
  if (!r.own && !r.room.empty()) sub = "Done \xC2\xB7 " + r.room;
  lv_obj_t* of = text(l, ui_font(S(type::kCaption)), theme_text_faint(), sub);
  lv_obj_align_to(of, a, LV_ALIGN_CENTER, 0, S(52));
  const int y = S(242), h = S(60);
  if (r.own) {
    button(l, kDisplayWidth / 2 - S(206), y, S(200), h, icon::kStop, "Stop", true, stop_cb, keep_id(g_view_ids, r.id),
           type::kTitle);
    button(l, kDisplayWidth / 2 + S(6), y, S(160), h, mdi::kPlus, "1 min", false, extend_cb, keep_id(g_view_ids, r.id),
           type::kTitle);
  } else {
    button(l, kDisplayWidth / 2 - S(120), y, S(240), h, icon::kStop, "Stop", true, stop_cb, keep_id(g_view_ids, r.id),
           type::kTitle);
  }
}

void many_rings(lv_obj_t* l, const std::vector<ShownRing>& rs) {
  lv_obj_t* title = text(l, ui_font_medium(S(type::kTitle)), theme_accent(),
                         std::to_string(rs.size()) + " are ringing");
  lv_obj_set_pos(title, X(12), S(18));
  lv_obj_t* list = ui_box(l, X(12), S(56), S(456), S(184));
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, S(8), 0);
  for (const auto& r : rs) {
    lv_obj_t* row = ui_surface(list, 0, 0, S(456), S(54), S(radius::kTile));
    lv_obj_t* ic = ui_icon(row, S(22), r.alarm() ? icon::kAlarm : icon::kBellRing, theme_accent());
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, S(12), 0);
    std::string nm = short_name(r.label, r.name) + (r.own || r.room.empty() ? "" : " \xC2\xB7 " + r.room);
    lv_obj_t* l2 = text(row, ui_font(S(type::kBody)), theme_text(), nm);
    lv_obj_align(l2, LV_ALIGN_LEFT_MID, S(44), 0);
    button(row, S(456 - 120), S(5), S(110), S(44), 0, "Stop", false, stop_cb, keep_id(g_view_ids, r.id), type::kLabel);
  }
  button(l, kDisplayWidth / 2 - S(130), S(252), S(260), S(56), icon::kStop, "Stop all", true, stop_all_cb, nullptr,
         type::kTitle);
}

void build_rings(const std::vector<ShownRing>& rs) {
  const bool black = g_dark || (rs.size() == 1 && rs[0].alarm());
  g_view = new_view(black ? lv_color_black() : theme_bg());
  if (rs.size() == 1) {
    lv_obj_t* c = text(g_view, ui_font(S(type::kLabel)), theme_text_dim(), ui::state().screensaver().time);
    lv_obj_align(c, LV_ALIGN_TOP_RIGHT, -kSideMargin, S(18));
    one_ring(g_view, rs[0]);
  } else {
    many_rings(g_view, rs);
  }
}

// ---- an alert, full screen (the design's card: a severity stripe, the icon, "URGENT · WEATHER", the title,
// "Until 4:00 AM · source", the body, Got it) ----
void build_alert(const VoiceNotice& n) {
  g_view = new_view(g_dark && n.urgent() ? lv_color_black() : theme_bg());
  lv_obj_t* l = g_view;
  const lv_color_t col = severity_color(n);
  lv_obj_t* stripe = ui_box(l, 0, 0, S(8), kDisplayHeight);
  lv_obj_set_style_bg_color(stripe, col, 0);
  lv_obj_set_style_bg_opa(stripe, LV_OPA_COVER, 0);
  chrome(l, false);
  const bool can_minimise = !n.urgent();
  int left = X(8);
  if (can_minimise) {
    lv_obj_t* b = ui::make_button(l, kSideMargin - S(8), S(8), S(52), S(44), alert_minimise_cb, nullptr);
    lv_obj_center(ui_icon(b, S(28), icon::kChevronDown, theme_text()));
    left = X(8) + S(52);
  }
  lv_obj_t* ic = ui::icon_chip(l, S(56), alert_icon(n), col, true);
  lv_obj_set_pos(ic, left, S(20));
  const int tx = left + S(68);
  const int tw = kDisplayWidth - tx - kSideMargin - S(96);  // the clock top right
  std::string over = upper(n.severity);
  if (!n.category.empty()) over += "  \xC2\xB7  " + upper(n.category);
  lv_obj_t* o = text(l, ui_font_medium(S(type::kCaption)), col, over);
  lv_obj_set_pos(o, tx, S(20));
  lv_obj_t* title = text(l, ui_font_medium(S(type::kHeadline)), theme_text(), n.title);
  lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(title, tw, lv_font_get_line_height(ui_font_medium(S(type::kHeadline))));
  lv_obj_set_pos(title, tx, S(40));
  std::string meta;
  const std::string until = local_hm(n.expires_at);
  if (!until.empty()) meta = "Until " + until;
  if (!n.source.empty()) meta += (meta.empty() ? "" : "  \xC2\xB7  ") + n.source;
  const int bw = kDisplayWidth - X(8) - kSideMargin;
  if (!meta.empty()) {
    lv_obj_t* m = text(l, ui_font(S(type::kCaption)), theme_text_dim(), meta);
    lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(m, bw, lv_font_get_line_height(ui_font(S(type::kCaption))));
    lv_obj_set_pos(m, X(8), S(92));
  }
  // The body scrolls when it is long; Got it stays put.
  lv_obj_t* box = ui_box(l, X(8), S(120), bw, S(128));
  lv_obj_add_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(box, LV_DIR_VER);
  lv_obj_t* body = text(box, ui_font(S(type::kBody)), theme_text(), n.text);
  lv_obj_set_width(body, bw - S(8));
  lv_label_set_long_mode(body, LV_LABEL_LONG_MODE_WRAP);
  button(l, kDisplayWidth - kSideMargin - S(160), S(258), S(160), S(52), icon::kCheck, "Got it", true, got_it_cb,
         keep_id(g_view_ids, n.id));
}

// ---- a banner (`show: banner`, Homespeak #185) ----
void banner_tap_cb(lv_event_t*) { g_av.dismiss(g_banner_id); }

// One or two lines in a strip across the top, under the chip band: the icon, the title, and the text when there is
// one. Over the photos too; a tap takes it away here.
void build_banner(const VoiceNotice& n) {
  const int w = kDisplayWidth * 9 / 10;
  g_banner = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_banner);
  lv_obj_set_size(g_banner, w, LV_SIZE_CONTENT);
  lv_obj_set_style_radius(g_banner, S(16), 0);
  lv_obj_set_style_bg_color(g_banner, theme_surface(), 0);
  lv_obj_set_style_bg_opa(g_banner, LV_OPA_90, 0);
  lv_obj_set_style_border_color(g_banner, severity_color(n), 0);
  lv_obj_set_style_border_width(g_banner, 1, 0);
  lv_obj_set_style_pad_hor(g_banner, S(16), 0);
  lv_obj_set_style_pad_ver(g_banner, S(10), 0);
  lv_obj_set_style_pad_column(g_banner, S(12), 0);
  lv_obj_set_flex_flow(g_banner, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(g_banner, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(g_banner, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_banner, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(g_banner, banner_tap_cb, LV_EVENT_SHORT_CLICKED, nullptr);
  ui_icon(g_banner, S(28), alert_icon(n), severity_color(n));
  lv_obj_t* col = lv_obj_create(g_banner);
  lv_obj_remove_style_all(col);
  const int tw = w - S(32) - S(28) - S(12);
  lv_obj_set_size(col, tw, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(col, S(2), 0);
  lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
  const lv_font_t* tf = ui_font_medium(S(type::kBody));
  lv_obj_t* t = text(col, tf, theme_text(), n.title);
  lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(t, tw, lv_font_get_line_height(tf));
  if (!n.text.empty()) {
    const lv_font_t* bf = ui_font(S(type::kCaption));
    lv_obj_t* b = text(col, bf, theme_text_dim(), n.text);
    lv_label_set_long_mode(b, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(b, tw, lv_font_get_line_height(bf));
  }
  lv_obj_align(g_banner, LV_ALIGN_TOP_MID, 0, S(3) + S(28) + S(8));
}

void close_banner() {
  if (g_banner != nullptr) {
    lv_obj_delete(g_banner);
    g_banner = nullptr;
  }
}

std::string view_signature(TimerScreen s, const std::vector<ShownRing>& rs, uint32_t now) {
  std::string sig = std::to_string(static_cast<int>(s)) + (g_dark ? "d" : "l");
  if (s == TimerScreen::Alert) {
    sig += "n" + g_alert_id;
    for (const auto& n : g_vs->notices()) {
      if (n.id == g_alert_id) sig += n.severity + n.title + n.text + n.source + n.category + n.icon;
    }
  } else if (s == TimerScreen::Ringing) {
    for (const auto& r : rs) sig += "r" + r.id + (r.own ? "o" : "x") + r.room;
  } else if (s == TimerScreen::Timers) {
    sig += "f" + g_tv.focus(now) + "a" + g_tv.armed(now);
    for (const VoiceTimer* t : TimerViews::running(*g_vs)) {
      sig += "t" + t->id + t->label + std::to_string(static_cast<long>(t->duration_s));
    }
  }
  return sig;
}

void close_view() {
  if (g_view != nullptr) {
    lv_obj_delete(g_view);
    g_view = nullptr;
  }
  g_live_view.clear();
  g_arcs.clear();
}

}  // namespace

void timer_ui_init(VoiceState* state, TimerSend send_fn) {
  g_vs = state;
  g_send = send_fn;
  g_chips = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_chips);
  lv_obj_set_size(g_chips, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(g_chips, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(g_chips, S(6), 0);
  lv_obj_align(g_chips, LV_ALIGN_TOP_MID, 0, S(3));
  lv_obj_remove_flag(g_chips, LV_OBJ_FLAG_SCROLLABLE);
}

void timer_ui_set_dark(bool dark) { g_dark = dark; }

static bool page_idle() { return ui::state().page() == "screensaver" || ui::state().page() == "cardPhoto"; }

void timer_ui_render(uint32_t now) {
  if (g_vs == nullptr) return;
  g_now = now;
  const bool idle = page_idle();
  g_tv.set_idle(idle);
  // The server's `show` / `hide` (1.6, #89): "how much time is left?" brings the timer view up, "close" takes it down.
  for (const VoiceViewRequest& r : g_vs->take_view_requests()) {
    if (r.view != "timers") continue;
    if (r.show) {
      g_tv.show(r.focus, r.reason, now);
    } else {
      g_tv.minimise(now);
    }
  }
  g_tv.update(*g_vs, now);
  g_av.update(*g_vs, now);
  const bool doorbell = ui::doorbell_shown();
  TimerScreen s = g_tv.screen(*g_vs, now, idle, g_dark, doorbell);
  // The takeover order (D103): an urgent alert, the doorbell, a ring, a normal alert. A turn the person started
  // covers a normal alert, never an urgent one.
  const bool person_turn = g_vs->turn_active() && !g_vs->alert_turn();
  const VoiceNotice* alert = g_av.urgent(*g_vs, now);
  if (alert == nullptr && s != TimerScreen::Ringing && !doorbell && !person_turn) {
    alert = g_av.shown(*g_vs, now, g_dark);
  }
  if (alert != nullptr) s = TimerScreen::Alert;
  // The voice overlay of a turn the person started covers a ring too (it rings on, as a chip in the band over the
  // overlay) and gives it back when the turn ends; the doorbell page is under the overlay already.
  if (person_turn && s == TimerScreen::Ringing) s = TimerScreen::None;
  g_alert_id = alert != nullptr ? alert->id : std::string();
  const std::vector<ShownRing> rs = TimerViews::rings(*g_vs);
  const std::string vsig = view_signature(s, rs, now);
  if (vsig != g_view_sig || s != g_shown) {
    g_view_sig = vsig;
    close_view();
    g_view_ids.clear();
    g_shown = s;
    if (s == TimerScreen::Timers) build_timers(now);
    if (s == TimerScreen::Ringing) build_rings(rs);
    if (s == TimerScreen::Alert) build_alert(*alert);
    if (g_view != nullptr) lv_obj_move_foreground(g_view);
  }
  // The next alarm on the clock and the photos: redrawn there when it changes (#94).
  const std::string alarm = next_alarm_text(now);
  if (alarm != g_alarm_shown) {
    g_alarm_shown = alarm;
    ui::refresh_idle_clock();
  }
  // The chips: over pages, held replies and the doorbell; not over a full view (it has its own).
  const std::string csig = chips_signature(rs, now);
  if (csig != g_chips_sig) {
    g_chips_sig = csig;
    rebuild_chips(rs, now);
    // The home page moves its clock down below the band while there are chips, and back up after (#91).
    const int band = lv_obj_get_child_count(g_chips) > 0 ? S(3) + S(28) + S(6) : 0;
    if (band != g_band_px) {
      g_band_px = band;
      if (ui::state().page() == "cardGrid") ui::request_rebuild();
    }
  }
  // Tell the server whether the timer view is up (or opened under the person's turn), so "close" can close it;
  // again after a reconnect.
  const bool link = g_vs->link_up();
  if (link != g_view_link) {
    g_view_link = link;
    g_view_sent = false;
  }
  // Under the person's turn it is up only if nothing else would cover it then: an alert full screen ("done" would
  // close the timer view instead of the alert).
  const bool covered = alert != nullptr || (person_turn && g_av.shown(*g_vs, now, g_dark) != nullptr);
  const bool view_up = s == TimerScreen::Timers ||
                       (person_turn && !covered && g_tv.timers_up(*g_vs, now, idle, g_dark, doorbell));
  if (link && view_up != g_view_sent) {
    g_view_sent = view_up;
    send(voice_msg_view("timers", view_up));
  }
  if (g_view == nullptr) {
    lv_obj_remove_flag(g_chips, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_chips);
  } else {
    lv_obj_add_flag(g_chips, LV_OBJ_FLAG_HIDDEN);
  }
  // A banner: over pages and the photos, not over a full view and not in a dark room (it never wakes the screen).
  const VoiceNotice* b = g_view == nullptr && !g_dark ? g_av.banner(*g_vs, now) : nullptr;
  const std::string bsig = b == nullptr ? std::string() : b->id + "\n" + b->severity + b->icon + b->title + "\n" + b->text;
  if (bsig != g_banner_sig) {
    g_banner_sig = bsig;
    close_banner();
    g_banner_id = b != nullptr ? b->id : std::string();
    if (b != nullptr) build_banner(*b);
  }
  if (g_banner != nullptr) lv_obj_move_foreground(g_banner);
  for (const auto& lv : g_live_chips) {
    if (const VoiceTimer* t = find_timer(lv.id)) lv_label_set_text(lv.label, voice_format_remaining(left_s(*t, now)).c_str());
  }
  for (const auto& lv : g_live_view) {
    if (const VoiceTimer* t = find_timer(lv.id)) lv_label_set_text(lv.label, voice_format_remaining(left_s(*t, now)).c_str());
  }
  for (const auto& a : g_arcs) {
    const VoiceTimer* t = find_timer(a.second);
    if (t == nullptr) continue;
    if (lv_obj_check_type(a.first, &lv_arc_class)) {
      lv_arc_set_value(a.first, permille_left(*t, now));
    } else {
      lv_bar_set_value(a.first, permille_left(*t, now), LV_ANIM_OFF);
    }
  }
}

bool timer_ui_covers() { return g_view != nullptr; }

int timer_ui_band_px() { return g_band_px; }

bool timer_ui_wakes(uint32_t now) {
  if (g_vs == nullptr) return false;
  // an urgent alert lights a dark room (D105); a normal or info one waits as a chip
  if (g_av.urgent(*g_vs, now) != nullptr) return true;
  return g_tv.wakes(*g_vs, now, page_idle(), g_dark, ui::doorbell_shown());
}

lv_obj_t* timer_ui_alarm_row(lv_obj_t* parent, int px, lv_color_t color) {
  lv_obj_t* row = ui_box(parent, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, px / 4, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  ui_icon(row, px, icon::kAlarm, color);
  ui_label(row, ui_font(px), color, "");
  timer_ui_alarm_row_update(row);
  return row;
}

void timer_ui_alarm_row_update(lv_obj_t* row) {
  if (row == nullptr || lv_obj_get_child_count(row) < 2) return;
  const std::string at = next_alarm_text(g_now);
  lv_label_set_text(lv_obj_get_child(row, 1), at.c_str());
  if (at.empty()) {
    lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
  }
}

bool timer_ui_ringing() { return g_shown == TimerScreen::Ringing; }

void timer_ui_tap(const std::string& what, const std::string& id) {
  if (what == "chip") g_tv.open(id, g_now);
  if (what == "rings") g_tv.open_rings(g_now);
  if (what == "cancel" && g_tv.cancel_tap(id, g_now)) send(voice_msg_timer_cancel(id));
  if (what == "minimise") minimise_cb(nullptr);
  if (what == "alert") g_av.open(id, g_now);
  if (what == "gotit") {
    send(voice_msg_notice_ack(id));
    g_vs->drop_notice(id);
  }
  if (what == "alert-minimise") g_av.minimise();
  g_view_sig.clear();
}
