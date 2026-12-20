// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "ui/voice_overlay.h"

#include <deque>
#include <vector>

#include "board/display.h"
#include "ui/ui_internal.h"

namespace {

VoiceState* g_vs = nullptr;
VoiceSend g_send = nullptr;
uint32_t g_rev = 0xFFFFFFFF;
uint32_t g_last_tick = 0;

// Turn overlay: the whole screen, under the header marks (built after it, so they stay on top).
lv_obj_t* g_bar = nullptr;     // the full-screen backdrop; takes taps
lv_obj_t* g_bar_icon = nullptr;
lv_obj_t* g_level = nullptr;
lv_obj_t* g_scroll = nullptr;  // heard, notice and reply, scrolled by touch when they don't fit
lv_obj_t* g_heard = nullptr;
lv_obj_t* g_notice = nullptr;  // a safe-mode refusal or a server error
lv_obj_t* g_reply = nullptr;
lv_obj_t* g_recipe = nullptr;  // a recipe under the reply: title, Ingredients, numbered Instructions
std::string g_heard_text, g_notice_text, g_reply_text;
VoiceRecipe g_recipe_shown;
uint32_t g_exchange = 0xFFFFFFFF;
bool g_follow = true;  // follow the speech until a finger touches the overlay
// A held reply (instructions): shown with a close button in place of the mic, until closed or timed out.
lv_obj_t* g_close = nullptr;
bool g_held_shown = false;
std::string g_held_left;   // the held reply a turn was shown over, and where it was scrolled to
int32_t g_held_left_y = 0;
bool g_overflow = false;     // the turn's words, as last drawn, don't fit in the view
bool g_notify_up = false;    // an add-on notification is up: a held reply steps aside for it
bool g_link_seen = false;
bool g_reading_sent = false;  // what the server was last told (`reading`)

// Header marks: mute, voice offline, timer chips.
lv_obj_t* g_mute = nullptr;
lv_obj_t* g_offline = nullptr;
lv_obj_t* g_chips = nullptr;
std::vector<std::string> g_chip_ids;
std::vector<lv_obj_t*> g_chip_labels;

// Home tile (on the page, rebuilt with it) and the sounds popup (top layer).
lv_obj_t* g_tile = nullptr;
lv_obj_t* g_tile_icon = nullptr;
lv_obj_t* g_tile_name = nullptr;
lv_obj_t* g_tile_info = nullptr;
bool g_tile_dirty = false;
bool g_mute_tile = false;  // the tile is a Mute button, not the sleep sound
lv_color_t mute_red() { return theme_bad(); }  // the header's mute mark
lv_obj_t* g_popup = nullptr;
std::string g_popup_sig;
std::deque<std::string> g_popup_ids;  // event user data for the popup's buttons (outlives page rebuilds)

// Voice requests (tap_listen, cancel, sound.*, timer.*, mute.set, reading) go only from a screen with a voice: a
// display-only screen would only get satellite{online:false} back.
void send(const std::string& m) {
  if (g_send != nullptr && g_vs != nullptr && g_vs->has_voice()) g_send(m);
}

void set_text(lv_obj_t* l, std::string& cache, const std::string& text) {
  if (l == nullptr || text == cache) return;
  cache = text;
  lv_label_set_text(l, text.c_str());
}

void show(lv_obj_t* o, bool on) {
  if (o == nullptr) return;
  if (on) {
    lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
}

void clear_on_delete_cb(lv_event_t* e) {
  auto** slot = static_cast<lv_obj_t**>(lv_event_get_user_data(e));
  if (*slot == lv_event_get_target_obj(e)) *slot = nullptr;
}

// ---- turn overlay ----
// A tap (not a drag: a scroll never ends in a click) cancels an open turn and hides the overlay.
// A held reply only closes with its close button: a tap while following a recipe keeps it.
void bar_tap_cb(lv_event_t*) {
  if (g_vs == nullptr) return;
  if (g_vs->showing_held(lv_tick_get())) return;
  if (g_vs->turn_active()) send(voice_msg("cancel"));
  g_vs->dismiss();
}

// Holding a finger on a held reply asks something (as on the clock): the reply stays until a new one.
void bar_long_cb(lv_event_t*) {
  if (g_vs == nullptr || !g_vs->showing_held(lv_tick_get())) return;
  lv_indev_t* indev = lv_indev_active();
  if (indev != nullptr) lv_indev_wait_release(indev);
  send(voice_msg("tap_listen"));
}

void close_cb(lv_event_t*) {
  if (g_vs != nullptr) g_vs->close_held();
}

// Any finger on the overlay (pressed, dragging or scrolling, released): it stays up (the linger restarts
// from the last touch) and stops following the speech. A scroll keeps sending PRESSING, never a click.
void bar_touch_cb(lv_event_t*) {
  if (g_vs == nullptr) return;
  g_vs->touch(lv_tick_get());
  g_follow = false;
}

void take_touches(lv_obj_t* o) {
  lv_obj_add_event_cb(o, bar_tap_cb, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(o, bar_long_cb, LV_EVENT_LONG_PRESSED, nullptr);
  lv_obj_add_event_cb(o, bar_touch_cb, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(o, bar_touch_cb, LV_EVENT_PRESSING, nullptr);
  lv_obj_add_event_cb(o, bar_touch_cb, LV_EVENT_RELEASED, nullptr);
}

lv_obj_t* wrapped_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color) {
  lv_obj_t* l = ui_label(parent, font, color, "");
  lv_obj_set_width(l, lv_pct(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  return l;
}

void build_bar() {
  g_bar = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_bar);
  lv_obj_set_size(g_bar, kDisplayWidth, kDisplayHeight);
  lv_obj_set_style_bg_color(g_bar, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(g_bar, LV_OPA_COVER, 0);
  lv_obj_remove_flag(g_bar, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_bar, LV_OBJ_FLAG_CLICKABLE);  // nothing under it takes taps
  take_touches(g_bar);

  // The header band (timer chips, mute and offline marks) stays clear.
  const int top = S(32);
  g_bar_icon = ui_icon(g_bar, S(32), voice_mdi::kMicrophone, theme_accent());
  lv_obj_set_pos(g_bar_icon, kSideMargin, top + S(4));
  g_level = lv_bar_create(g_bar);
  lv_obj_set_size(g_level, S(36), S(6));
  lv_obj_align_to(g_level, g_bar_icon, LV_ALIGN_OUT_BOTTOM_MID, 0, S(4));
  lv_bar_set_range(g_level, 0, 100);
  lv_obj_set_style_bg_color(g_level, theme_surface(), LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_level, theme_accent(), LV_PART_INDICATOR);
  // The held reply's close button, where the mic is during a turn.
  g_close = ui::make_button(g_bar, kSideMargin - S(8), top, S(52), S(52), close_cb, nullptr);
  lv_obj_center(ui_icon(g_close, S(30), mdi::kClose, theme_text()));
  lv_obj_add_flag(g_close, LV_OBJ_FLAG_HIDDEN);

  const int text_x = kSideMargin + S(56);
  g_scroll = ui_box(g_bar, text_x, top, kDisplayWidth - text_x - kSideMargin / 2, kDisplayHeight - top);
  lv_obj_add_flag(g_scroll, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_scroll, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_scroll_dir(g_scroll, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(g_scroll, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_style_pad_right(g_scroll, kSideMargin / 2, 0);  // text clear of the scrollbar
  lv_obj_set_style_pad_top(g_scroll, S(4), 0);
  lv_obj_set_style_pad_bottom(g_scroll, S(16), 0);
  lv_obj_set_style_pad_row(g_scroll, S(10), 0);
  lv_obj_set_style_width(g_scroll, S(3), LV_PART_SCROLLBAR);
  lv_obj_set_style_radius(g_scroll, S(2), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_color(g_scroll, theme_text_dim(), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(g_scroll, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_flex_flow(g_scroll, LV_FLEX_FLOW_COLUMN);
  take_touches(g_scroll);

  g_heard = wrapped_label(g_scroll, ui_font(S(18)), theme_text_dim());
  g_notice = wrapped_label(g_scroll, ui_font_medium(S(20)), theme_warn());
  g_reply = wrapped_label(g_scroll, ui_font_medium(S(22)), theme_text());
  g_recipe = lv_obj_create(g_scroll);
  lv_obj_remove_style_all(g_recipe);
  lv_obj_set_size(g_recipe, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(g_recipe, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(g_recipe, S(6), 0);
  lv_obj_remove_flag(g_recipe, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_recipe, LV_OBJ_FLAG_EVENT_BUBBLE);  // touches reach the scroll view
  lv_obj_add_flag(g_recipe, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(g_bar, LV_OBJ_FLAG_HIDDEN);
}

// ---- a recipe ----
// Big enough to follow from across the kitchen: the title larger than the reply, the section names in the
// accent colour with space above them, each ingredient and step on its own line with a hanging bullet or number.
lv_obj_t* recipe_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const std::string& text) {
  lv_obj_t* l = wrapped_label(parent, font, color);
  lv_label_set_text(l, text.c_str());
  lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
  return l;
}

void recipe_section(const char* name) {
  lv_obj_t* h = recipe_label(g_recipe, ui_font_medium(S(20)), theme_accent(), name);
  lv_obj_set_style_pad_top(h, S(10), 0);
}

// One item: its mark ("•", "3.") in a column of its own, the text wrapping beside it.
void recipe_item(const std::string& mark, const std::string& text, int mark_w, int gap_above) {
  lv_obj_t* row = lv_obj_create(g_recipe);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, S(6), 0);
  lv_obj_set_style_pad_top(row, gap_above, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(row, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_t* m = ui_label(row, ui_font_medium(S(22)), theme_accent(), mark.c_str());
  lv_obj_set_width(m, mark_w);
  lv_obj_set_style_text_align(m, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_add_flag(m, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_t* t = recipe_label(row, ui_font_medium(S(22)), theme_text(), text);
  lv_obj_set_width(t, 1);
  lv_obj_set_flex_grow(t, 1);
}

void set_recipe(const VoiceRecipe& r) {
  if (g_recipe == nullptr) return;
  if (r == g_recipe_shown) return;
  g_recipe_shown = r;
  lv_obj_clean(g_recipe);
  show(g_recipe, !r.empty());
  if (r.empty()) return;
  lv_obj_t* title = recipe_label(g_recipe, ui_font_medium(S(30)), theme_text(), r.title);
  lv_obj_set_style_pad_top(title, S(4), 0);
  std::string meta;
  if (!r.serves.empty()) meta = "Serves " + r.serves;
  if (!r.time.empty()) meta += (meta.empty() ? "" : "   \xC2\xB7   ") + r.time;
  if (!meta.empty()) recipe_label(g_recipe, ui_font(S(20)), theme_text_dim(), meta);
  if (!r.ingredients.empty()) {
    recipe_section("Ingredients");
    for (const auto& i : r.ingredients) recipe_item("\xE2\x80\xA2", i, S(14), 0);
  }
  if (!r.steps.empty()) {
    recipe_section("Instructions");
    const int mark_w = r.steps.size() >= 10 ? S(36) : S(24);  // "25." or "9.", right-aligned
    for (size_t k = 0; k < r.steps.size(); ++k) {
      recipe_item(std::to_string(k + 1) + ".", r.steps[k], mark_w, k == 0 ? 0 : S(6));
    }
  }
}

// While the reply is spoken, keep the words being said (estimated from the time since speaking
// began) in the upper third of the view. Only ever scrolls down; stops once a finger touches it.
void follow_speech(uint32_t now) {
  if (!g_follow || g_vs->phase() != VoicePhase::Speaking || g_reply_text.empty()) return;
  lv_obj_update_layout(g_scroll);
  const size_t len = voice_utf8_length(g_reply_text);
  size_t at = g_vs->spoken_chars(now);
  if (at > len) at = len;
  lv_point_t pos;
  lv_label_get_letter_pos(g_reply, static_cast<uint32_t>(at), &pos);
  const int32_t target = lv_obj_get_y(g_reply) + pos.y - lv_obj_get_content_height(g_scroll) / 3;
  const int32_t max_y = lv_obj_get_scroll_y(g_scroll) + lv_obj_get_scroll_bottom(g_scroll);
  const int32_t y = target < max_y ? target : max_y;
  if (y > lv_obj_get_scroll_y(g_scroll)) lv_obj_scroll_to_y(g_scroll, y, LV_ANIM_ON);
}

// Whether the turn's words overflow the view as now laid out. The voice state holds a final reply that does.
bool measure_overflow() {
  lv_obj_update_layout(g_scroll);
  return lv_obj_get_scroll_y(g_scroll) + lv_obj_get_scroll_bottom(g_scroll) > S(2);
}

void set_mode(bool held) {
  g_held_shown = held;
  show(g_close, held);
  show(g_bar_icon, !held);
  show(g_level, !held);
}

void update_held() {
  const std::string& heard = g_vs->held_heard();
  const VoiceRecipe& recipe = g_vs->held_recipe();
  // With a recipe, the spoken summary ("...it's on the screen") isn't shown: the recipe starts at the top.
  static const std::string kNone;
  const std::string& reply = recipe.empty() ? g_vs->held_reply() : kNone;
  const std::string& notice = g_vs->held_notice();
  // The reply just read stays where it was scrolled to; after a turn shown over it, it comes back where it
  // was left; a different reply starts at the top.
  const bool same = heard == g_heard_text && reply == g_reply_text && notice == g_notice_text &&
                    recipe == g_recipe_shown;
  if (!g_held_shown) set_mode(true);
  set_text(g_heard, g_heard_text, heard);
  set_text(g_notice, g_notice_text, notice);
  set_text(g_reply, g_reply_text, reply);
  show(g_heard, !heard.empty());
  show(g_notice, !notice.empty());
  show(g_reply, !reply.empty());
  set_recipe(recipe);
  if (!same) {
    lv_obj_update_layout(g_scroll);
    lv_obj_scroll_to_y(g_scroll, reply == g_held_left ? g_held_left_y : 0, LV_ANIM_OFF);
  }
}

void update_bar(uint32_t now) {
  const bool held = g_vs->showing_held(now);
  const bool on = g_vs->overlay_visible(now) && !(held && g_notify_up);
  show(g_bar, on);
  if (!on) return;
  if (held) {
    update_held();
    return;
  }
  if (g_held_shown) {
    g_held_left = g_vs->held_reply();
    g_held_left_y = lv_obj_get_scroll_y(g_scroll);
    set_mode(false);
    g_exchange = 0xFFFFFFFF;  // a turn over a held reply starts at the top
  }
  if (g_vs->exchange() != g_exchange) {  // a new question: back to the top, following the speech
    g_exchange = g_vs->exchange();
    g_follow = true;
    lv_obj_scroll_to_y(g_scroll, 0, LV_ANIM_OFF);
  }
  const VoicePhase p = g_vs->phase();
  std::string heard = g_vs->heard();
  if (heard.empty() && p == VoicePhase::Listening) heard = g_vs->follow_up() ? "Anything else?" : "Listening...";
  // With a recipe, the spoken summary isn't shown (nor followed): the recipe is.
  std::string reply = g_vs->recipe().empty() ? g_vs->reply() : std::string();
  if (reply.empty() && g_vs->recipe().empty() && p == VoicePhase::Thinking) reply = "...";
  std::string notice = g_vs->refused();
  if (!g_vs->error().empty()) notice += (notice.empty() ? "" : "\n") + g_vs->error();
  const bool text_changed = heard != g_heard_text || notice != g_notice_text || reply != g_reply_text ||
                            g_vs->recipe() != g_recipe_shown;
  set_text(g_heard, g_heard_text, heard);
  set_text(g_notice, g_notice_text, notice);
  set_text(g_reply, g_reply_text, reply);
  show(g_heard, !heard.empty());
  show(g_notice, !notice.empty());
  show(g_reply, !reply.empty());
  set_recipe(g_vs->recipe());
  if (text_changed) g_overflow = measure_overflow();
  g_vs->note_overflow(g_overflow, now);
  const float db = g_vs->level_db();
  int pct = static_cast<int>((db + 60.f) * 2.f);  // -60 dBFS .. -10 dBFS
  if (pct < 0 || p != VoicePhase::Listening) pct = 0;
  if (pct > 100) pct = 100;
  lv_bar_set_value(g_level, pct, LV_ANIM_OFF);
  lv_obj_set_style_text_color(g_bar_icon, p == VoicePhase::Listening ? theme_accent() : theme_text_dim(), 0);
  follow_speech(now);
}

// ---- header marks ----
void chip_cb(lv_event_t* e) {
  const auto idx = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
  if (idx < g_chip_ids.size()) send(voice_msg_timer_cancel(g_chip_ids[idx]));
}

void build_marks() {
  g_mute = ui_icon(lv_layer_top(), S(22), voice_mdi::kMicrophoneOff, mute_red());
  lv_obj_align(g_mute, LV_ALIGN_TOP_RIGHT, -8 - S(30), 4);
  lv_obj_add_flag(g_mute, LV_OBJ_FLAG_HIDDEN);
  g_offline = ui_icon(lv_layer_top(), S(18), voice_mdi::kMicrophoneOff, theme_text_dim());
  lv_obj_align(g_offline, LV_ALIGN_TOP_LEFT, 8, 4);
  lv_obj_add_flag(g_offline, LV_OBJ_FLAG_HIDDEN);
  g_chips = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_chips);
  lv_obj_set_size(g_chips, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(g_chips, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(g_chips, S(6), 0);
  lv_obj_align(g_chips, LV_ALIGN_TOP_MID, 0, 2);
  lv_obj_remove_flag(g_chips, LV_OBJ_FLAG_SCROLLABLE);
}

void rebuild_chips() {
  lv_obj_clean(g_chips);
  g_chip_ids.clear();
  g_chip_labels.clear();
  for (const auto& t : g_vs->timers()) {
    lv_obj_t* c = lv_obj_create(g_chips);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, LV_SIZE_CONTENT, S(26));
    lv_obj_set_style_radius(c, S(13), 0);
    lv_obj_set_style_bg_color(c, theme_surface(), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(c, S(8), 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(c, S(4), 0);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, chip_cb, LV_EVENT_SHORT_CLICKED, reinterpret_cast<void*>(g_chip_ids.size()));
    ui_icon(c, S(16), voice_mdi::kTimer, theme_accent());
    g_chip_labels.push_back(ui_label(c, ui_font_medium(S(16)), theme_text(), ""));
    g_chip_ids.push_back(t.id);
  }
}

void update_marks(uint32_t now) {
  show(g_mute, g_vs->muted());
  show(g_offline, g_vs->offline());
  const auto& ts = g_vs->timers();
  bool same = ts.size() == g_chip_ids.size();
  for (size_t i = 0; same && i < ts.size(); ++i) same = ts[i].id == g_chip_ids[i];
  if (!same) rebuild_chips();
  for (size_t i = 0; i < ts.size() && i < g_chip_labels.size(); ++i) {
    std::string text = voice_format_remaining(g_vs->remaining_s(ts[i].ends_at, now));
    lv_label_set_text(g_chip_labels[i], text.c_str());
  }
}

// ---- sleep sounds: home tile and popup ----
void close_popup() {
  if (g_popup != nullptr) {
    lv_obj_delete(g_popup);
    g_popup = nullptr;
    g_popup_sig.clear();
  }
  g_popup_ids.clear();
}

void popup_close_cb(lv_event_t*) { close_popup(); }

void popup_sound_cb(lv_event_t* e) {
  const char* id = static_cast<const char*>(lv_event_get_user_data(e));
  const VoicePlaying& p = g_vs->sound();
  send(p.playing && p.sound == id ? voice_msg("sound.stop") : voice_msg_sound_play(id));
}

void popup_volume_cb(lv_event_t* e) {
  const int dir = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  send(voice_msg_sound_volume(g_vs->sound().volume + dir));
}

int sleep_minutes_now(uint32_t now) {
  const auto& e = g_vs->sound().ends_at;
  return e ? static_cast<int>(g_vs->remaining_s(*e, now) / 60.0 + 0.5) : 0;
}

void popup_sleep_cb(lv_event_t*) {
  send(voice_msg_sound_minutes(voice_next_sleep_minutes(sleep_minutes_now(lv_tick_get()))));
}

std::string popup_signature() {
  const VoicePlaying& p = g_vs->sound();
  std::string s = std::to_string(p.playing) + p.sound + "/" + std::to_string(p.volume) + "/" +
                  std::to_string(p.ends_at ? static_cast<long>(*p.ends_at) : 0);
  for (const auto& c : g_vs->catalog()) s += "|" + c.id;
  return s;
}

void build_popup(uint32_t now) {
  close_popup();
  g_popup = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_popup);
  lv_obj_set_size(g_popup, kDisplayWidth, kDisplayHeight);
  lv_obj_set_style_bg_color(g_popup, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(g_popup, LV_OPA_80, 0);
  lv_obj_add_flag(g_popup, LV_OBJ_FLAG_CLICKABLE);  // nothing under it takes taps
  lv_obj_remove_flag(g_popup, LV_OBJ_FLAG_SCROLLABLE);
  g_popup_sig = popup_signature();

  lv_obj_t* panel = ui_box(g_popup, X(20), S(16), S(440), S(288));
  lv_obj_set_style_bg_color(panel, theme_bg(), 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(panel, S(12), 0);
  lv_obj_t* title = ui_label(panel, ui_font_medium(S(22)), theme_text(), "Sleep sounds");
  lv_obj_set_pos(title, S(16), S(12));
  lv_obj_t* close = ui::make_button(panel, S(440 - 56), S(6), S(48), S(40), popup_close_cb, nullptr);
  lv_obj_center(ui_icon(close, S(24), mdi::kClose, theme_text()));

  const VoicePlaying& p = g_vs->sound();
  const auto& cat = g_vs->catalog();
  // The sounds, three to a row; scrolls when the catalog has more than six.
  lv_obj_t* grid = ui_box(panel, S(12), S(54), S(420), S(160));
  lv_obj_add_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(grid, LV_DIR_VER);
  lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_row(grid, S(8), 0);
  lv_obj_set_style_pad_column(grid, S(8), 0);
  for (const auto& snd : cat) {
    g_popup_ids.push_back(snd.id);
    lv_obj_t* b = ui::make_button(grid, 0, 0, S(132), S(70), popup_sound_cb, g_popup_ids.back().c_str());
    const bool on = p.playing && p.sound == snd.id;
    if (on) lv_obj_set_style_bg_color(b, theme_accent(), 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    const uint32_t cp = voice_icon_cp(snd.icon);
    ui_icon(b, S(30), cp ? cp : voice_mdi::kMusicNote, theme_text());
    lv_obj_t* name = ui_label(b, ui_font(S(15)), theme_text(), snd.display.c_str());
    lv_obj_set_width(name, S(124));
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
  }

  const int y = S(220);
  lv_obj_t* minus = ui::make_button(panel, S(12), y, S(56), S(52), popup_volume_cb, reinterpret_cast<void*>(-1));
  lv_obj_center(ui_icon(minus, S(28), mdi::kMinus, theme_text()));
  lv_obj_t* vol = ui_label(panel, ui_font_medium(S(22)), theme_text(), "");
  lv_label_set_text_fmt(vol, "Volume %d", p.volume);
  lv_obj_set_pos(vol, S(78), y + S(14));
  lv_obj_t* plus = ui::make_button(panel, S(186), y, S(56), S(52), popup_volume_cb, reinterpret_cast<void*>(1));
  lv_obj_center(ui_icon(plus, S(28), mdi::kPlus, theme_text()));
  lv_obj_t* sleep = ui::make_button(panel, S(256), y, S(172), S(52), popup_sleep_cb, nullptr);
  const int mins = sleep_minutes_now(now);
  std::string st = mins > 0 ? "Off in " + std::to_string(mins) + " min" : "Sleep timer";
  lv_obj_center(ui_label(sleep, ui_font(S(18)), theme_text(), st.c_str()));
}

void tile_tap_cb(lv_event_t*) {
  // Mute button: flip the screen's own mute (a device muted by its switch stays muted).
  send(g_mute_tile ? voice_msg_mute_set(!g_vs->screen_muted()) : voice_msg("sound.toggle"));
}

void tile_long_cb(lv_event_t*) {
  if (g_mute_tile) return;
  lv_indev_t* indev = lv_indev_active();
  if (indev != nullptr) lv_indev_wait_release(indev);
  build_popup(lv_tick_get());
}

void update_mute_tile() {
  const bool muted = g_vs->muted();
  show(g_tile, true);
  const std::string icon = utf8_encode(muted ? voice_mdi::kMicrophoneOff : voice_mdi::kMicrophone);
  lv_label_set_text(g_tile_icon, icon.c_str());
  lv_obj_set_style_text_color(g_tile_icon, muted ? mute_red() : theme_text_dim(), 0);
  lv_label_set_text(g_tile_name, muted ? "Muted" : "Mute");
  lv_obj_set_style_text_color(g_tile_name, muted ? mute_red() : theme_text(), 0);
  lv_label_set_text(g_tile_info, muted ? (g_vs->screen_muted() ? "Tap to unmute" : "Muted on device") : "Mic on");
  lv_obj_set_style_border_color(g_tile, mute_red(), 0);
  lv_obj_set_style_border_width(g_tile, muted ? 2 : 0, 0);
}

void update_tile(uint32_t now) {
  if (g_tile == nullptr) return;
  if (g_mute_tile) {
    update_mute_tile();
    return;
  }
  const VoiceSound* s = g_vs->tile_sound();
  show(g_tile, s != nullptr);
  if (s == nullptr) return;
  const VoicePlaying& p = g_vs->sound();
  const uint32_t cp = voice_icon_cp(s->icon);
  const std::string icon = utf8_encode(cp ? cp : voice_mdi::kMusicNote);
  lv_label_set_text(g_tile_icon, icon.c_str());
  lv_obj_set_style_text_color(g_tile_icon, p.playing ? theme_accent() : theme_text_dim(), 0);
  lv_label_set_text(g_tile_name, s->display.c_str());
  std::string info;
  if (!p.playing) {
    info = "Off";
  } else {
    info = "Vol " + std::to_string(p.volume);
    if (p.ends_at) info += "  " + voice_format_remaining(g_vs->remaining_s(*p.ends_at, now));
  }
  lv_label_set_text(g_tile_info, info.c_str());
}

void clock_tap_cb(lv_event_t*) { send(voice_msg("tap_listen")); }

void screen_long_cb(lv_event_t* e) {
  // Only the page background: a long-press on a tile still opens its detail popup.
  if (lv_event_get_target_obj(e) != lv_event_get_current_target_obj(e)) return;
  lv_indev_t* indev = lv_indev_active();
  if (indev != nullptr) lv_indev_wait_release(indev);
  send(voice_msg("tap_listen"));
}

}  // namespace

namespace ui {

void voice_screen_hooks(lv_obj_t* scr) {
  if (g_vs == nullptr) return;
  lv_obj_add_event_cb(scr, screen_long_cb, LV_EVENT_LONG_PRESSED, nullptr);
}

void voice_home_hooks(lv_obj_t* scr, lv_obj_t* clock, const Scale& sc, const Rect& tile) {
  if (g_vs == nullptr) return;
  if (clock != nullptr) {
    lv_obj_add_flag(clock, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(clock, clock_tap_cb, LV_EVENT_SHORT_CLICKED, nullptr);
  }
  // The sleep-sound tile (or the Mute button), right of the clock.
  g_tile = make_button(scr, sc.x(tile.x), sc.s(tile.y), sc.s(tile.w), sc.s(tile.h), tile_tap_cb, nullptr);
  lv_obj_set_style_radius(g_tile, sc.s(radius::kButton), 0);
  home_clock_keep_left_of(sc.x(tile.x) - sc.s(8));
  lv_obj_add_event_cb(g_tile, tile_long_cb, LV_EVENT_LONG_PRESSED, nullptr);
  lv_obj_add_event_cb(g_tile, clear_on_delete_cb, LV_EVENT_DELETE, &g_tile);
  lv_obj_set_flex_flow(g_tile, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(g_tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  g_tile_icon = ui_icon(g_tile, sc.s(36), voice_mdi::kMusicNote, theme_text_dim());
  g_tile_name = ui_label(g_tile, ui_font(sc.s(16)), theme_text(), "");
  g_tile_info = ui_label(g_tile, ui_font(sc.s(14)), theme_text_dim(), "");
  g_tile_dirty = true;
}

}  // namespace ui

void voice_ui_init(VoiceState* state, VoiceSend send_fn, bool mute_tile) {
  g_vs = state;
  g_mute_tile = mute_tile;
  g_send = send_fn;
  build_bar();
  build_marks();
}

bool voice_ui_wants_screen(uint32_t now_ms) {
  return g_vs != nullptr && (g_vs->turn_active() || g_vs->overlay_visible(now_ms) || g_popup != nullptr);
}

bool voice_ui_covers_screen() {
  return (g_bar != nullptr && !lv_obj_has_flag(g_bar, LV_OBJ_FLAG_HIDDEN)) || g_popup != nullptr;
}

bool voice_ui_holds_screen(uint32_t now_ms) { return g_vs != nullptr && g_vs->held(now_ms); }

void voice_ui_render(uint32_t now) {
  if (g_vs == nullptr) return;
  // Tell the server whether a held reply is up, so "close" or "done" can close it (again after a reconnect).
  const bool link = g_vs->link_up();
  if (link != g_link_seen) {
    g_link_seen = link;
    g_reading_sent = false;
  }
  if (link && g_vs->reading(now) != g_reading_sent) {
    g_reading_sent = !g_reading_sent;
    send(voice_msg_reading(g_reading_sent));
  }
  const bool notify = ui::state().page() == "popupNotify";
  const bool bar_up = g_bar != nullptr && !lv_obj_has_flag(g_bar, LV_OBJ_FLAG_HIDDEN);
  const bool tick = now - g_last_tick >= 1000;
  // A turn's linger ending over a held reply, or a notification coming or going, redraws at once.
  const bool changed = g_vs->revision() != g_rev || notify != g_notify_up ||
                       (bar_up && g_vs->showing_held(now) != g_held_shown);
  g_notify_up = notify;
  if (!changed && !tick && !g_tile_dirty && !g_vs->overlay_visible(now) && g_bar != nullptr &&
      lv_obj_has_flag(g_bar, LV_OBJ_FLAG_HIDDEN)) {
    return;
  }
  if (!changed && !tick && !g_tile_dirty) {
    // Only the linger timeout can change what's shown.
    if (!g_vs->overlay_visible(now)) show(g_bar, false);
    return;
  }
  if (tick) g_last_tick = now;
  g_rev = g_vs->revision();
  g_tile_dirty = false;
  update_bar(now);
  update_marks(now);
  update_tile(now);
  if (g_popup != nullptr && popup_signature() != g_popup_sig) build_popup(now);
}
