#include <unity.h>

#include <cstdio>
#include <string>

#include "core/panel_config.h"
#include "core/voice_state.h"

void setUp() {}
void tearDown() {}

static void connect(VoiceState& v, uint32_t now = 1000) {
  v.set_link(true, now);
  v.apply(R"({"t":"hello","server_time":1000000.0})", now);
  v.apply(R"({"t":"satellite","online":true})", now);
}

static void test_offline_mark() {
  VoiceState v;
  TEST_ASSERT_TRUE(v.offline());
  v.set_link(true, 0);
  TEST_ASSERT_TRUE(v.offline());  // link up, satellite not yet
  v.apply(R"({"t":"satellite","online":true})", 0);
  TEST_ASSERT_FALSE(v.offline());
  v.set_link(false, 10);
  TEST_ASSERT_TRUE(v.offline());
  TEST_ASSERT_FALSE(v.satellite_online());
}

static void test_turn_overlay_lifecycle() {
  VoiceState v;
  connect(v);
  TEST_ASSERT_FALSE(v.overlay_visible(1000));
  v.apply(R"({"t":"state","phase":"listening","turn":1})", 1000);
  TEST_ASSERT_TRUE(v.overlay_visible(1000));
  TEST_ASSERT_TRUE(v.turn_active());
  const uint32_t r = v.revision();
  v.apply(R"({"t":"level","db":-30.2})", 1100);
  TEST_ASSERT_TRUE(v.revision() > r);
  TEST_ASSERT_FLOAT_WITHIN(0.01, -30.2, v.level_db());
  TEST_ASSERT_FALSE(v.apply(R"({"t":"level","db":-30.0})", 1200));  // under 0.5 dB: no redraw
  v.apply(R"({"t":"heard","text":"turn off my","final":false})", 1300);
  v.apply(R"({"t":"heard","text":"turn off my lamp","final":true})", 1400);
  v.apply(R"({"t":"state","phase":"thinking","turn":1})", 1400);
  v.apply(R"({"t":"reply","text":"Done.","final":true})", 2000);
  TEST_ASSERT_EQUAL_STRING("turn off my lamp", v.heard().c_str());
  TEST_ASSERT_EQUAL_STRING("Done.", v.reply().c_str());
  // follow-up window, then a second exchange replaces the answer once new words arrive
  v.apply(R"({"t":"state","phase":"listening","turn":1,"follow_up":true})", 2500);
  TEST_ASSERT_TRUE(v.follow_up());
  v.apply(R"({"t":"heard","text":"and the fan","final":false})", 3000);
  TEST_ASSERT_EQUAL_STRING("", v.reply().c_str());
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 5000);
  TEST_ASSERT_FALSE(v.turn_active());
  TEST_ASSERT_TRUE(v.overlay_visible(5000 + VoiceState::kLingerMs - 1));
  TEST_ASSERT_FALSE(v.overlay_visible(5000 + VoiceState::kLingerMs));
}

static void test_tap_dismisses_until_next_turn() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"listening","turn":1})", 1000);
  v.apply(R"({"t":"heard","text":"hi","final":true})", 1000);
  v.dismiss();
  TEST_ASSERT_FALSE(v.overlay_visible(1001));
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 2000);
  v.apply(R"({"t":"state","phase":"listening","turn":2})", 3000);
  TEST_ASSERT_TRUE(v.overlay_visible(3000));
  TEST_ASSERT_EQUAL_STRING("", v.heard().c_str());  // the last turn's words are gone
}

static void test_link_drop_ends_turn() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"speaking","turn":1})", 1000);
  v.set_link(false, 1500);
  TEST_ASSERT_FALSE(v.turn_active());
  TEST_ASSERT_FALSE(v.overlay_visible(1500));
}

static void test_timers_and_clock() {
  VoiceState v;
  connect(v, 1000);
  v.apply(R"({"t":"timers","list":[{"id":"a1","label":"tea","duration_s":300,"ends_at":1000300.0},)"
          R"({"id":"b2","label":"","duration_s":60,"ends_at":1000060.5}]})",
          1000);
  TEST_ASSERT_EQUAL(2, v.timers().size());
  TEST_ASSERT_EQUAL_STRING("tea", v.timers()[0].label.c_str());
  TEST_ASSERT_FLOAT_WITHIN(0.01, 300.0, v.remaining_s(v.timers()[0].ends_at, 1000));
  TEST_ASSERT_FLOAT_WITHIN(0.01, 290.0, v.remaining_s(v.timers()[0].ends_at, 11000));
  TEST_ASSERT_FLOAT_WITHIN(0.01, 0.0, v.remaining_s(v.timers()[1].ends_at, 100000));
  v.apply(R"({"t":"timers","list":[]})", 2000);
  TEST_ASSERT_EQUAL(0, v.timers().size());
}

static void test_sounds_and_tile() {
  VoiceState v;
  connect(v);
  TEST_ASSERT_NULL(v.tile_sound());
  v.apply(R"({"t":"sounds","catalog":[{"id":"ocean","display":"Ocean","icon":"mdi:waves","offline":true},)"
          R"({"id":"rain","display":"Rain","icon":"mdi:weather-pouring","offline":false}],"default":"ocean","last":null})",
          1000);
  TEST_ASSERT_EQUAL_STRING("ocean", v.tile_sound()->id.c_str());  // the default
  v.apply(R"({"t":"sound","playing":true,"sound":"rain","volume":4,"ends_at":1001800.0})", 1000);
  TEST_ASSERT_EQUAL_STRING("rain", v.tile_sound()->id.c_str());
  TEST_ASSERT_EQUAL(4, v.sound().volume);
  TEST_ASSERT_TRUE(v.sound().ends_at.has_value());
  v.apply(R"({"t":"sound","playing":false,"sound":"rain","volume":4,"ends_at":null})", 2000);
  TEST_ASSERT_EQUAL_STRING("rain", v.tile_sound()->id.c_str());  // the last played
  TEST_ASSERT_FALSE(v.sound().ends_at.has_value());
  TEST_ASSERT_EQUAL_HEX32(0xF078D, voice_icon_cp("mdi:waves"));
  TEST_ASSERT_EQUAL_HEX32(0, voice_icon_cp("mdi:nope"));
}

static void test_mute_and_errors() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"mute","state":true})", 0);
  TEST_ASSERT_TRUE(v.muted());
  v.apply(R"({"t":"error","message":"The nightstand speaker is offline."})", 0);
  TEST_ASSERT_EQUAL_STRING("The nightstand speaker is offline.", v.error().c_str());
  TEST_ASSERT_FALSE(v.apply("not json", 0));
  TEST_ASSERT_FALSE(v.apply(R"({"t":"ping"})", 0));
  TEST_ASSERT_FALSE(v.apply(R"({"no_t":1})", 0));
}

static void test_outgoing_messages() {
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"tap_listen\"}", voice_msg("tap_listen").c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"sound.play\",\"sound\":\"ocean\"}", voice_msg_sound_play("ocean").c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"sound.volume\",\"level\":8}", voice_msg_sound_volume(12).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"sound.volume\",\"level\":0}", voice_msg_sound_volume(-1).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"sound.minutes\",\"n\":30}", voice_msg_sound_minutes(30).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"sound.minutes\",\"n\":null}", voice_msg_sound_minutes(0).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"timer.cancel\",\"id\":\"a\\\"b\"}", voice_msg_timer_cancel("a\"b").c_str());
}

static void test_formatting_and_steps() {
  TEST_ASSERT_EQUAL_STRING("4:05", voice_format_remaining(244.2).c_str());
  TEST_ASSERT_EQUAL_STRING("0:00", voice_format_remaining(-3).c_str());
  TEST_ASSERT_EQUAL_STRING("1:02:03", voice_format_remaining(3723).c_str());
  TEST_ASSERT_EQUAL(15, voice_next_sleep_minutes(0));
  TEST_ASSERT_EQUAL(30, voice_next_sleep_minutes(17));
  TEST_ASSERT_EQUAL(0, voice_next_sleep_minutes(90));
}

static void test_voice_url() {
  auto u = parse_voice_url("ws://10.0.2.50:8765");
  TEST_ASSERT_TRUE(u.has_value());
  TEST_ASSERT_EQUAL_STRING("10.0.2.50", u->host.c_str());
  TEST_ASSERT_EQUAL(8765, u->port);
  u = parse_voice_url("ws://voice.lan/");
  TEST_ASSERT_TRUE(u.has_value());
  TEST_ASSERT_EQUAL(8765, u->port);
  for (const char* bad : {"", "http://h:1", "ws://", "ws://h:0", "ws://h:99999", "ws://h/v1", "ws://u@h",
                          "ws://h:12a", "ws://h h"}) {
    TEST_ASSERT_FALSE_MESSAGE(parse_voice_url(bad).has_value(), bad);
  }
}

static void test_long_reply_kept_whole() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"thinking","turn":1})", 1000);
  std::string text;
  for (int i = 0; i < 400; ++i) text += "word" + std::to_string(i) + " ";
  text += "café — end.";
  std::string json = R"({"t":"reply","final":true,"text":")" + text + R"("})";
  TEST_ASSERT_TRUE(v.apply(json, 1000));
  TEST_ASSERT_EQUAL(text.size(), v.reply().size());
  TEST_ASSERT_EQUAL_STRING(text.c_str(), v.reply().c_str());
  // escaped non-ASCII (the server's json.dumps) arrives as UTF-8
  v.apply(R"({"t":"reply","final":true,"text":"café — ok"})", 1100);
  TEST_ASSERT_EQUAL_STRING("caf\xc3\xa9 \xe2\x80\x94 ok", v.reply().c_str());
  TEST_ASSERT_EQUAL(9, voice_utf8_length(v.reply()));
}

static void test_long_reply_lingers_longer_and_touch_keeps_it() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"speaking","turn":1})", 1000);
  v.apply(R"({"t":"reply","text":"Done.","final":true})", 1000);
  TEST_ASSERT_EQUAL(VoiceState::kLingerMs + 5 * VoiceState::kReadMsPerChar, v.linger_ms());
  v.apply((R"({"t":"reply","final":true,"text":")" + std::string(400, 'a') + R"("})").c_str(), 1000);
  TEST_ASSERT_EQUAL(VoiceState::kLingerMs + 400 * VoiceState::kReadMsPerChar, v.linger_ms());
  v.apply((R"({"t":"reply","final":true,"text":")" + std::string(5000, 'a') + R"("})").c_str(), 1000);
  TEST_ASSERT_EQUAL(VoiceState::kLingerMs + VoiceState::kMaxReadMs, v.linger_ms());  // capped
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 2000);
  const uint32_t linger = v.linger_ms();
  TEST_ASSERT_TRUE(v.overlay_visible(2000 + linger - 1));
  // a finger on the overlay late in the linger: it counts again from the touch
  v.touch(2000 + linger - 100);
  TEST_ASSERT_TRUE(v.overlay_visible(2000 + linger + 1000));
  TEST_ASSERT_TRUE(v.overlay_visible(2000 + 2 * linger - 101));
  TEST_ASSERT_FALSE(v.overlay_visible(2000 + 2 * linger - 100));
  // a new turn forgets the touch
  v.apply(R"({"t":"state","phase":"listening","turn":2})", 200000);
  v.apply(R"({"t":"heard","text":"hi","final":true})", 200000);
  v.apply(R"({"t":"state","phase":"idle","turn":2})", 201000);
  TEST_ASSERT_FALSE(v.overlay_visible(201000 + VoiceState::kLingerMs));
}

static void test_spoken_chars_and_exchanges() {
  VoiceState v;
  connect(v);
  const uint32_t e0 = v.exchange();
  v.apply(R"({"t":"state","phase":"thinking","turn":1})", 1000);
  TEST_ASSERT_EQUAL(e0 + 1, v.exchange());
  TEST_ASSERT_EQUAL(0, v.spoken_chars(5000));  // not speaking yet
  v.apply(R"({"t":"state","phase":"speaking","turn":1})", 2000);
  TEST_ASSERT_EQUAL(0, v.spoken_chars(2000));
  TEST_ASSERT_EQUAL(2 * VoiceState::kSpokenCharsPerSec, v.spoken_chars(4000));
  v.apply(R"({"t":"reply","text":"First answer.","final":true})", 4000);
  v.apply(R"({"t":"state","phase":"listening","turn":1,"follow_up":true})", 5000);
  TEST_ASSERT_EQUAL(0, v.spoken_chars(6000));
  TEST_ASSERT_EQUAL(e0 + 1, v.exchange());  // the answer stays up through the follow-up window
  v.apply(R"({"t":"heard","text":"and","final":false})", 6000);
  TEST_ASSERT_EQUAL(e0 + 2, v.exchange());  // new words: a new exchange
  v.apply(R"({"t":"state","phase":"speaking","turn":1})", 7000);
  TEST_ASSERT_EQUAL(VoiceState::kSpokenCharsPerSec, v.spoken_chars(8000));
}

static void test_refused_shown_until_next_exchange() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"thinking","turn":1})", 1000);
  const char* words = "Safe mode: I can lock the front door or tell you if it's locked, but I can't unlock it from here.";
  TEST_ASSERT_TRUE(v.apply(std::string(R"({"t":"refused","reason":"safe_mode","text":")") + words + R"("})", 1000));
  TEST_ASSERT_EQUAL_STRING(words, v.refused().c_str());
  v.apply(R"({"t":"reply","text":"Sorry, I can't do that.","final":true})", 1500);
  TEST_ASSERT_EQUAL_STRING(words, v.refused().c_str());  // whatever the reply says
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 2000);
  TEST_ASSERT_TRUE(v.overlay_visible(2000 + VoiceState::kLingerMs));  // reading time covers it
  v.apply(R"({"t":"state","phase":"listening","turn":2})", 100000);
  TEST_ASSERT_EQUAL_STRING("", v.refused().c_str());
}

static PanelConfig good() {
  PanelConfig c;
  c.wifi_ssid = "net";
  c.mqtt_host = "broker";
  c.panel = "nightstand-ryan";
  c.admin_pass = "admin-secret";
  return c;
}

static void test_voice_config_rules() {
  PanelConfig c = good();
  TEST_ASSERT_FALSE(validate(c).has_value());  // voice is optional
  c.voice_url = "ws://voice:8765";
  TEST_ASSERT_TRUE(validate(c).has_value());   // needs a token
  c.voice_token = "0123456789abcdef0123";
  TEST_ASSERT_FALSE(validate(c).has_value());
  c.voice_url = "http://voice:8765";
  TEST_ASSERT_TRUE(validate(c).has_value());
}

static void test_voice_token_kept_only_for_same_server() {
  PanelConfig stored = good();
  stored.voice_url = "ws://voice:8765";
  stored.voice_token = "stored-token-0123456789";
  PanelConfig form = stored;
  form.voice_token = "";
  form.admin_pass = "";
  TEST_ASSERT_EQUAL_STRING("stored-token-0123456789", merge_form(stored, form).voice_token.c_str());
  form.voice_url = "ws://elsewhere:8765";
  TEST_ASSERT_EQUAL_STRING("", merge_form(stored, form).voice_token.c_str());
  TEST_ASSERT_EQUAL_STRING("", setup_form_model(stored).voice_token.c_str());
}

// ---- held replies (instructions) ----

static const uint32_t kHold = VoiceState::kHoldMs;

// One turn: asked, answered (final), spoken, then idle at `end`. The UI reports overflow when `overflows`.
static void answer(VoiceState& v, int turn, const char* heard, const char* reply, bool overflows, uint32_t start,
                   uint32_t end) {
  char buf[256];
  snprintf(buf, sizeof(buf), R"({"t":"state","phase":"listening","turn":%d})", turn);
  v.apply(buf, start);
  snprintf(buf, sizeof(buf), R"({"t":"heard","text":"%s","final":true})", heard);
  v.apply(buf, start + 100);
  std::string r = std::string(R"({"t":"reply","final":true,"text":")") + reply + "\"}";
  v.apply(r, start + 200);
  v.note_overflow(overflows, start + 250);
  snprintf(buf, sizeof(buf), R"({"t":"state","phase":"speaking","turn":%d})", turn);
  v.apply(buf, start + 300);
  snprintf(buf, sizeof(buf), R"({"t":"state","phase":"idle","turn":%d})", turn);
  v.apply(buf, end);
}

static void test_long_reply_held_until_closed() {
  VoiceState v;
  connect(v);
  answer(v, 1, "how do I make rice", "Rinse a cup of rice...", true, 1000, 20000);
  TEST_ASSERT_TRUE(v.held(20000));
  TEST_ASSERT_TRUE(v.showing_held(20000));
  TEST_ASSERT_EQUAL_STRING("Rinse a cup of rice...", v.held_reply().c_str());
  TEST_ASSERT_EQUAL_STRING("how do I make rice", v.held_heard().c_str());
  TEST_ASSERT_TRUE(v.reading(20000));
  // long after the ordinary linger and reading time, still up
  TEST_ASSERT_TRUE(v.overlay_visible(20000 + VoiceState::kLingerMs + VoiceState::kMaxReadMs + 1000));
  TEST_ASSERT_TRUE(v.overlay_visible(20000 + kHold - 1));
  v.close_held();
  TEST_ASSERT_FALSE(v.overlay_visible(20001));
  TEST_ASSERT_FALSE(v.reading(20001));
}

static void test_held_reply_times_out_after_last_touch() {
  VoiceState v;
  connect(v);
  answer(v, 1, "recipe", "Step one...", true, 1000, 10000);
  v.touch(10000 + kHold - 1000);  // scrolled with a second to spare
  TEST_ASSERT_TRUE(v.overlay_visible(10000 + kHold + 1000));
  TEST_ASSERT_TRUE(v.overlay_visible(10000 + 2 * kHold - 1001));
  TEST_ASSERT_FALSE(v.overlay_visible(10000 + 2 * kHold - 1000));
  TEST_ASSERT_FALSE(v.reading(10000 + 2 * kHold));
  v.touch(10000 + 2 * kHold + 5);  // a touch after it timed out doesn't bring it back
  TEST_ASSERT_FALSE(v.held(10000 + 2 * kHold + 6));
}

static void test_short_reply_not_held_and_replaces_held() {
  VoiceState v;
  connect(v);
  answer(v, 1, "what time is it", "It's 9:41.", false, 1000, 3000);
  TEST_ASSERT_FALSE(v.held(3000));
  TEST_ASSERT_FALSE(v.overlay_visible(3000 + v.linger_ms()));  // as before
  answer(v, 2, "recipe", "Long recipe", true, 10000, 30000);
  TEST_ASSERT_TRUE(v.held(30000));
  answer(v, 3, "what's the weather", "Sunny.", false, 40000, 42000);
  TEST_ASSERT_FALSE(v.held(42000));  // a new reply replaces it
  TEST_ASSERT_TRUE(v.overlay_visible(42000));
  TEST_ASSERT_EQUAL_STRING("Sunny.", v.reply().c_str());
  TEST_ASSERT_FALSE(v.overlay_visible(42000 + v.linger_ms()));
}

static void test_new_long_reply_replaces_held() {
  VoiceState v;
  connect(v);
  answer(v, 1, "rice", "Rice recipe", true, 1000, 5000);
  answer(v, 2, "beans", "Beans recipe", true, 6000, 9000);
  TEST_ASSERT_EQUAL_STRING("Beans recipe", v.held_reply().c_str());
  TEST_ASSERT_TRUE(v.showing_held(9000));
}

static void test_steps_held_even_when_they_fit() {
  VoiceState v;
  connect(v);
  answer(v, 1, "reset the router", "1. Unplug it.\n2. Wait ten seconds.\n3. Plug it back in.", false, 1000, 5000);
  TEST_ASSERT_TRUE(v.held(5000));
}

static void test_stop_keeps_held_reply() {
  VoiceState v;
  connect(v);
  answer(v, 1, "recipe", "Long recipe", true, 1000, 5000);
  // "stop" / "stop listening": the server ends the turn with no reply
  v.apply(R"({"t":"state","phase":"listening","turn":2})", 6000);
  TEST_ASSERT_TRUE(v.overlay_visible(6000));
  TEST_ASSERT_FALSE(v.showing_held(6000));  // the new turn shows over it
  TEST_ASSERT_TRUE(v.reading(6000));
  v.apply(R"({"t":"heard","text":"stop","final":true})", 6500);
  v.apply(R"({"t":"state","phase":"thinking","turn":2})", 6500);
  v.apply(R"({"t":"state","phase":"idle","turn":2})", 6600);
  TEST_ASSERT_TRUE(v.held(6600));
  TEST_ASSERT_TRUE(v.showing_held(6600));  // straight back to it, without the "stop" lingering
  TEST_ASSERT_EQUAL_STRING("Long recipe", v.held_reply().c_str());
}

static void test_tap_on_turn_over_held_reply_goes_back_to_it() {
  VoiceState v;
  connect(v);
  answer(v, 1, "recipe", "Long recipe", true, 1000, 5000);
  v.apply(R"({"t":"state","phase":"listening","turn":2})", 6000);
  v.dismiss();  // the UI also sends cancel
  TEST_ASSERT_TRUE(v.showing_held(6001));
  v.apply(R"({"t":"state","phase":"idle","turn":2})", 6100);
  TEST_ASSERT_TRUE(v.showing_held(6100));
}

static void test_alert_turn_keeps_held_reply() {
  VoiceState v;
  connect(v);
  answer(v, 1, "recipe", "Long recipe", true, 1000, 5000);
  v.apply(R"({"t":"state","phase":"speaking","turn":2})", 60000);
  v.apply(R"({"t":"reply","text":"Your pasta timer is done.","final":true})", 60000);
  v.apply(R"({"t":"state","phase":"listening","turn":2,"alert":true})", 62000);
  TEST_ASSERT_FALSE(v.showing_held(62000));  // the ringing timer's turn is on top
  TEST_ASSERT_TRUE(v.held(62000));  // still held underneath
  v.apply(R"({"t":"heard","text":"stop","final":true})", 63000);
  v.apply(R"({"t":"state","phase":"idle","turn":2})", 63500);
  TEST_ASSERT_TRUE(v.held(63500));
  TEST_ASSERT_EQUAL_STRING("Long recipe", v.held_reply().c_str());
  // a long announcement is never held, even one that overflows
  v.apply(R"({"t":"state","phase":"speaking","turn":3})", 70000);
  v.apply(R"({"t":"reply","text":"Your pasta and bread timers are done.","final":true})", 70000);
  v.apply(R"({"t":"state","phase":"listening","turn":3,"alert":true})", 71000);
  v.note_overflow(true, 71000);
  v.apply(R"({"t":"state","phase":"idle","turn":3})", 72000);
  TEST_ASSERT_EQUAL_STRING("Long recipe", v.held_reply().c_str());
}

static void test_follow_up_holds_the_last_answer() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"listening","turn":1})", 1000);
  v.apply(R"({"t":"heard","text":"how do I make rice","final":true})", 1100);
  v.apply(R"({"t":"reply","text":"Long rice recipe","final":true})", 1200);
  v.note_overflow(true, 1250);
  TEST_ASSERT_TRUE(v.reading(1250));  // the server can tell "done" closes it, even before the turn ends
  v.apply(R"({"t":"state","phase":"listening","turn":1,"follow_up":true})", 9000);
  v.apply(R"({"t":"heard","text":"thanks","final":false})", 9500);
  TEST_ASSERT_TRUE(v.held(9500));
  TEST_ASSERT_EQUAL_STRING("Long rice recipe", v.held_reply().c_str());
  TEST_ASSERT_EQUAL_STRING("thanks", v.heard().c_str());
  TEST_ASSERT_EQUAL_STRING("", v.reply().c_str());
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 10000);
  TEST_ASSERT_TRUE(v.showing_held(10000));
}

static void test_server_close_closes_it() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"listening","turn":1})", 1000);
  v.apply(R"({"t":"heard","text":"recipe","final":true})", 1100);
  v.apply(R"({"t":"reply","text":"Long recipe","final":true})", 1200);
  v.note_overflow(true, 1250);
  v.apply(R"({"t":"state","phase":"listening","turn":1,"follow_up":true})", 9000);
  v.apply(R"({"t":"heard","text":"done","final":true})", 9500);
  v.apply(R"({"t":"close"})", 9600);
  TEST_ASSERT_FALSE(v.overlay_visible(9600));
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 9700);
  TEST_ASSERT_FALSE(v.overlay_visible(9700));
  TEST_ASSERT_FALSE(v.reading(9700));
  // the next turn shows as usual
  v.apply(R"({"t":"state","phase":"listening","turn":2})", 20000);
  TEST_ASSERT_TRUE(v.overlay_visible(20000));
}

static void test_overflow_measured_after_the_turn_ended() {
  VoiceState v;
  connect(v);
  // the final reply and idle arrive before the UI draws it (no speech)
  v.apply(R"({"t":"state","phase":"thinking","turn":1})", 1000);
  v.apply(R"({"t":"reply","text":"Long recipe","final":true})", 1200);
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 1200);
  TEST_ASSERT_FALSE(v.held(1200));
  v.note_overflow(true, 1300);
  TEST_ASSERT_TRUE(v.held(1300));
  TEST_ASSERT_TRUE(v.showing_held(1300));
}

static void test_reminder_outside_a_turn_never_held() {
  VoiceState v;
  connect(v);
  answer(v, 1, "time", "9:41", false, 1000, 2000);
  v.apply(R"({"t":"reply","text":"Reminder: take out the bins, and the recycling, tonight.","final":true})", 90000);
  v.note_overflow(true, 90100);
  TEST_ASSERT_FALSE(v.held(90100));
}

static void test_tapped_away_reply_not_held() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"speaking","turn":1})", 1000);
  v.apply(R"({"t":"reply","text":"Long recipe","final":true})", 1000);
  v.note_overflow(true, 1100);
  v.dismiss();
  TEST_ASSERT_FALSE(v.reading(1100));
  v.apply(R"({"t":"state","phase":"idle","turn":1})", 1500);
  TEST_ASSERT_FALSE(v.held(1500));
}

static void test_held_through_link_drop() {
  VoiceState v;
  connect(v);
  v.apply(R"({"t":"state","phase":"speaking","turn":1})", 1000);
  v.apply(R"({"t":"reply","text":"Long recipe","final":true})", 1000);
  v.note_overflow(true, 1100);
  v.set_link(false, 5000);
  TEST_ASSERT_TRUE(v.showing_held(5000));
}

static void test_steps_detection() {
  TEST_ASSERT_TRUE(voice_reply_is_steps("1. Rinse.\n2. Boil."));
  TEST_ASSERT_TRUE(voice_reply_is_steps("Here's how:\n  1) Rinse.\n  2) Boil.\nDone."));
  TEST_ASSERT_TRUE(voice_reply_is_steps("- flour\n- water"));
  TEST_ASSERT_TRUE(voice_reply_is_steps("Step 1 rinse\nStep 2 boil"));
  TEST_ASSERT_TRUE(voice_reply_is_steps("\xE2\x80\xA2 one\n\xE2\x80\xA2 two"));
  TEST_ASSERT_FALSE(voice_reply_is_steps("1. Rinse the rice."));
  TEST_ASSERT_FALSE(voice_reply_is_steps("It's 72 degrees.\n2024 was warm."));
  TEST_ASSERT_FALSE(voice_reply_is_steps("-5 degrees\n-3 tomorrow"));
  TEST_ASSERT_FALSE(voice_reply_is_steps(""));
  TEST_ASSERT_EQUAL_STRING(R"({"t":"reading","on":true})", voice_msg_reading(true).c_str());
  TEST_ASSERT_EQUAL_STRING(R"({"t":"reading","on":false})", voice_msg_reading(false).c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_offline_mark);
  RUN_TEST(test_turn_overlay_lifecycle);
  RUN_TEST(test_tap_dismisses_until_next_turn);
  RUN_TEST(test_link_drop_ends_turn);
  RUN_TEST(test_timers_and_clock);
  RUN_TEST(test_sounds_and_tile);
  RUN_TEST(test_mute_and_errors);
  RUN_TEST(test_outgoing_messages);
  RUN_TEST(test_formatting_and_steps);
  RUN_TEST(test_long_reply_kept_whole);
  RUN_TEST(test_long_reply_lingers_longer_and_touch_keeps_it);
  RUN_TEST(test_spoken_chars_and_exchanges);
  RUN_TEST(test_refused_shown_until_next_exchange);
  RUN_TEST(test_voice_url);
  RUN_TEST(test_voice_config_rules);
  RUN_TEST(test_voice_token_kept_only_for_same_server);
  RUN_TEST(test_long_reply_held_until_closed);
  RUN_TEST(test_held_reply_times_out_after_last_touch);
  RUN_TEST(test_short_reply_not_held_and_replaces_held);
  RUN_TEST(test_new_long_reply_replaces_held);
  RUN_TEST(test_steps_held_even_when_they_fit);
  RUN_TEST(test_stop_keeps_held_reply);
  RUN_TEST(test_tap_on_turn_over_held_reply_goes_back_to_it);
  RUN_TEST(test_alert_turn_keeps_held_reply);
  RUN_TEST(test_follow_up_holds_the_last_answer);
  RUN_TEST(test_server_close_closes_it);
  RUN_TEST(test_overflow_measured_after_the_turn_ended);
  RUN_TEST(test_reminder_outside_a_turn_never_held);
  RUN_TEST(test_tapped_away_reply_not_held);
  RUN_TEST(test_held_through_link_drop);
  RUN_TEST(test_steps_detection);
  return UNITY_END();
}
