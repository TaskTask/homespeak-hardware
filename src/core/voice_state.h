// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// What the voice overlay shows, built from the voice server's screen messages (nightstand-voice
// docs/protocol.md, "Screen <-> server"). Portable: no LVGL or Arduino, unit tested natively.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

enum class VoicePhase { Idle, Listening, Thinking, Speaking };

struct VoiceTimer {
  std::string id, label;
  std::string kind = "timer";  // timer | alarm
  std::string name;            // what to call it: "pasta timer", "5 minute timer", "8 AM alarm"
  std::string clock;           // an alarm's time ("6:30 AM")
  double duration_s = 0;
  double ends_at = 0;  // server clock, epoch seconds
  bool ringing = false;
  bool alarm() const { return kind == "alarm"; }
};

// A timer or alarm ringing anywhere in the house (`rings`, Homespeak D104): every screen gets them all, so any
// screen can stop any ring. `device` is the voice device it rings on, `room` that device's room.
struct VoiceRing {
  std::string id, kind, name, label, clock, device, room;
  double duration_s = 0;
  double ends_at = 0;
  bool alarm() const { return kind == "alarm"; }
};

// A text alert for this screen (`notice`, Homespeak protocol 1.5, #92). Title and text are untrusted: shown as
// they are. `ack` "required": it stays up until Got it (urgent).
struct VoiceNotice {
  std::string id, kind, severity, title, text, icon, category, source, ack;
  double expires_at = 0;  // server clock
  // `show: banner` (protocol 1.12, Homespeak #185): a strip over the page for show_s seconds, no Got it, no chip.
  std::string show;
  int show_s = 0;
  bool urgent() const { return severity == "urgent"; }
  bool info() const { return severity == "info"; }
  bool banner() const { return show == "banner" && !urgent(); }
};

// The server asks for a built-in view (`show` / `hide`, Homespeak protocol 1.6, #89): the timers when asked
// "how much time is left?" (reason "asked") or a timer was just set ("set"). The timer screens take them.
struct VoiceViewRequest {
  std::string view, focus, reason;
  bool show = true;  // false: `hide`
};

struct VoiceSound {
  std::string id, display, icon;  // icon: "mdi:waves"
  bool offline = false;
};

// A recipe the server sent for the screen (`recipe`, after show_recipe): shown as a title, an Ingredients
// list and numbered Instructions, and held like other instructions. The server cleans up the model's words
// (no bullets, numbers or markdown in the items).
struct VoiceRecipe {
  static constexpr size_t kMaxIngredients = 40;
  static constexpr size_t kMaxSteps = 25;
  std::string title, serves, time;
  std::vector<std::string> ingredients, steps;
  bool empty() const { return ingredients.empty() && steps.empty(); }
  bool operator==(const VoiceRecipe& o) const {
    return title == o.title && serves == o.serves && time == o.time && ingredients == o.ingredients &&
           steps == o.steps;
  }
  bool operator!=(const VoiceRecipe& o) const { return !(*this == o); }
};

struct VoicePlaying {
  bool playing = false;
  std::string sound;
  int volume = 3;
  std::optional<double> ends_at;  // sleep timer, server clock
};

// The protocol version this screen speaks (nightstand-voice docs/protocol.md, "Versions").
inline constexpr int kVoiceProtoMajor = 1;
inline constexpr int kVoiceProtoMinor = 1;  // 1.1: mute.set

class VoiceState {
 public:
  // The overlay stays this long after a reply ends (or the turn goes idle), unless tapped away,
  // plus reading time for a long reply (kReadMsPerChar, at most kMaxReadMs), counted from the
  // later of the turn's end and the last touch on the overlay.
  static constexpr uint32_t kLingerMs = 8000;
  static constexpr uint32_t kReadMsPerChar = 50;  // ~20 characters a second
  static constexpr uint32_t kMaxReadMs = 52000;
  // How fast the reply is spoken, for following it on screen: ~150 words a minute.
  static constexpr uint32_t kSpokenCharsPerSec = 15;
  static constexpr int kMaxVolume = 8;
  // A long reply (instructions, a recipe: one that doesn't fit on the screen, or a list of steps) is held on
  // the screen after the turn ends, until closed (the close button, or "close"/"done" said to the server) or
  // until this long after the last touch on it. Change it here.
  static constexpr uint32_t kHoldMs = 15u * 60u * 1000u;

  // One text message from the server. Returns true if anything shown changed. Unknown messages are ignored.
  bool apply(std::string_view json, uint32_t now_ms);
  // The WebSocket link went up or down. Down clears the turn (a turn never survives a reconnect).
  void set_link(bool up, uint32_t now_ms);

  bool link_up() const { return link_; }
  bool satellite_online() const { return satellite_; }
  // The screen's device has a voice: the server sent a satellite message since its last hello. Homespeak sends one
  // right after hello only to a screen whose device has a voice; a display-only screen (the lab wall) never gets
  // one. Kept over a dropped link, so a voice screen still marks the link down. Without it the screen shows no mic
  // mark and sends no voice requests.
  bool has_voice() const { return voice_; }
  // The "voice offline" mark: the screen has a voice, and the link or the satellite is down.
  bool offline() const { return voice_ && (!link_ || !satellite_); }
  // The server's hello named another protocol major: the link must stop (no reconnect) until the
  // firmware is updated. Logged by the board, which drops the link.
  bool incompatible() const { return server_major_ != 0 && server_major_ != kVoiceProtoMajor; }
  int server_major() const { return server_major_; }

  VoicePhase phase() const { return phase_; }
  bool follow_up() const { return follow_up_; }
  float level_db() const { return level_db_; }
  const std::string& heard() const { return heard_; }
  const std::string& reply() const { return reply_; }
  const std::string& error() const { return error_; }
  // The server's own words for a request it refused (safe mode: unlocking, opening the garage).
  const std::string& refused() const { return refused_; }
  // The turn's recipe (empty if none).
  const VoiceRecipe& recipe() const { return recipe_; }
  bool muted() const { return mute_; }
  // Muted by this screen's mute button (mute.screen, protocol 1.1): what the button toggles.
  bool screen_muted() const { return screen_mute_; }
  // This screen's device's timers and alarms, in the order they were set (never re-sorted).
  const std::vector<VoiceTimer>& timers() const { return timers_; }
  // Every ring in the house (`rings`); has_rings() is false until a server that sends them has.
  const std::vector<VoiceRing>& rings() const { return rings_; }
  bool has_rings() const { return have_rings_; }
  // The alerts up for this screen, in the order they came (`notice`, taken down by `notice.close`). Cleared when
  // the server says hello: it sends again what is up, so one acknowledged while the link was down goes.
  const std::vector<VoiceNotice>& notices() const { return notices_; }
  // The `show` / `hide` requests since the last call, oldest first (at most a few kept).
  std::vector<VoiceViewRequest> take_view_requests() { return std::move(view_requests_); }
  // Got it here: gone at once, before the server's notice.close.
  void drop_notice(const std::string& id);
  // This turn was opened by the server for a ringing timer or alarm (an alert turn: "stop" needs no wake word).
  bool alert_turn() const { return alert_turn_ && turn_active(); }
  const std::vector<VoiceSound>& catalog() const { return catalog_; }
  const VoicePlaying& sound() const { return sound_; }

  // Whether the overlay is up: the turn (heard / reply / level), or a held reply.
  bool overlay_visible(uint32_t now_ms) const;
  // Only the turn's part of it.
  bool turn_visible(uint32_t now_ms) const;
  // A tap on the overlay hides the turn until the next one. A held reply stays (close_held() closes it).
  void dismiss() { dismissed_ = true; ++rev_; }
  // A finger on the overlay (press, drag, scroll): the linger countdown, and a held reply's, start again from now.
  void touch(uint32_t now_ms);

  // ---- a held reply (instructions) ----
  // The UI reports whether the turn's words (heard, notice, reply) overflow the overlay as last drawn.
  void note_overflow(bool overflows, uint32_t now_ms);
  // Whether the current reply is long enough to hold: a recipe, or final and overflowing or a list of steps.
  bool reply_is_long() const;
  // Whether a held reply is up (or the open turn's reply will be held when it ends): told to the server
  // (`reading`), so "close" or "done" can close it.
  bool reading(uint32_t now_ms) const;
  // A held reply that hasn't timed out or been closed.
  bool held(uint32_t now_ms) const;
  // The overlay shows the held reply (rather than a turn): held, and no turn up or lingering.
  bool showing_held(uint32_t now_ms) const;
  const std::string& held_heard() const { return held_heard_; }
  const std::string& held_reply() const { return held_reply_; }
  const std::string& held_notice() const { return held_notice_; }
  const VoiceRecipe& held_recipe() const { return held_recipe_; }
  // The close button, or the server's `close`: the held reply goes, and so does the turn's (it won't be held).
  void close_held();
  // How long the overlay stays after the turn ends (or after the last touch): kLingerMs plus reading time.
  uint32_t linger_ms() const;
  // Bumped when a new exchange starts (a new turn, or a follow-up's first words replace the answer):
  // the overlay scrolls back to the top and follows the speech again.
  uint32_t exchange() const { return exchange_; }
  // Roughly how many characters (code points) of the reply have been spoken so far; 0 unless speaking.
  size_t spoken_chars(uint32_t now_ms) const;
  // Whether a turn is open (listening, thinking or speaking): the screen wakes to its readable floor.
  bool turn_active() const { return phase_ != VoicePhase::Idle; }

  // The server's clock now, from hello.server_time and the local ms clock. 0 before any hello.
  double server_now(uint32_t now_ms) const;
  // Seconds left on a timer or the sleep timer, never negative.
  double remaining_s(double ends_at, uint32_t now_ms) const;

  // The sound the home tile shows: the playing one, else the last played, else the default. Null if none.
  const VoiceSound* tile_sound() const;
  const VoiceSound* find_sound(const std::string& id) const;

  // Bumped on every change; the UI redraws when it moves.
  uint32_t revision() const { return rev_; }

 private:
  bool link_ = false;
  bool satellite_ = false;
  int server_major_ = 0;  // from the server's hello.proto; 0 before it (or from a server older than 1.0)
  VoicePhase phase_ = VoicePhase::Idle;
  bool follow_up_ = false;
  float level_db_ = -90.f;
  std::string heard_, reply_, error_, refused_;
  VoiceRecipe recipe_;
  bool reply_final_ = false;
  // The answer a follow-up's first words replaced, kept until that exchange says something: a follow-up that
  // hears nothing after all (noise, an empty transcript) puts it back.
  bool have_prev_ = false;
  std::string prev_heard_, prev_reply_, prev_refused_;
  VoiceRecipe prev_recipe_;
  uint32_t idle_since_ms_ = 0;
  bool touched_ = false;
  uint32_t touch_ms_ = 0;
  uint32_t speaking_since_ms_ = 0;
  uint32_t exchange_ = 0;
  bool dismissed_ = true;
  bool voice_ = false;
  bool mute_ = false;
  bool screen_mute_ = false;
  std::vector<VoiceTimer> timers_;
  std::vector<VoiceRing> rings_;
  bool have_rings_ = false;
  std::vector<VoiceNotice> notices_;
  std::vector<VoiceViewRequest> view_requests_;
  std::vector<VoiceSound> catalog_;
  std::string default_, last_;
  VoicePlaying sound_;
  bool have_clock_ = false;
  double clock_base_s_ = 0;
  uint32_t clock_base_ms_ = 0;
  uint32_t rev_ = 0;
  // A held reply.
  bool alert_turn_ = false;  // this turn rang a timer or alarm: its announcement is never held
  bool overflow_ = false;
  bool pending_hold_ = false;  // the turn ended with a reply the UI may yet report as overflowing
  bool hold_ = false;
  uint32_t hold_touch_ms_ = 0;
  std::string held_heard_, held_reply_, held_notice_;
  VoiceRecipe held_recipe_;
  void turn_ended(uint32_t now_ms);
  void restore_prev();
  void hold_reply(uint32_t now_ms);
};

// A reply that reads as a list of steps: two or more lines starting "1." / "2)" / "-" / "*" / "Step 3".
bool voice_reply_is_steps(std::string_view text);

// Code points in a UTF-8 string.
size_t voice_utf8_length(std::string_view s);

// "4:05" for 245 s, "1:02:03" for an hour or more.
std::string voice_format_remaining(double seconds);
// The sleep-timer steps the sounds popup cycles through: off, 15, 30, 60, 90 minutes.
int voice_next_sleep_minutes(int current_minutes);

// Messages the screen sends.
std::string voice_msg(std::string_view t);  // {"t":"<t>"}
std::string voice_msg_sound_play(const std::string& id);
std::string voice_msg_sound_volume(int level);
std::string voice_msg_sound_minutes(int minutes);  // 0 clears the sleep timer (n: null)
std::string voice_msg_timer_cancel(const std::string& id);
std::string voice_msg_timer_stop(const std::vector<std::string>& ids);  // {"t":"timer.stop","ids":[...]}
std::string voice_msg_timer_extend(const std::string& id, int seconds);  // +1 min: {"t":"timer.extend",...}
std::string voice_msg_notice_ack(const std::string& id);  // Got it on an alert: {"t":"notice.ack","id":...}
std::string voice_msg_reading(bool on);
std::string voice_msg_view(const std::string& name, bool on);  // {"t":"view","name":"timers","on":true} (1.6)
std::string voice_msg_mute_set(bool on);  // {"t":"mute.set","state":true}: the screen's mute button (1.1)  // {"t":"reading","on":true}: a held reply is up (or not)

// "mdi:waves" -> its Material Design Icons code point, for the icons the voice catalog uses; 0 if unknown.
uint32_t voice_icon_cp(std::string_view mdi_name);
namespace voice_mdi {
constexpr uint32_t kMicrophone = 0xF036C;
constexpr uint32_t kMicrophoneOff = 0xF036D;
constexpr uint32_t kTimer = 0xF051B;
constexpr uint32_t kMusicNote = 0xF0388;
constexpr uint32_t kWeatherNight = 0xF0594;
constexpr uint32_t kVolumeHigh = 0xF057E;
}  // namespace voice_mdi

// wss://host[:port][/] (TLS, default port 8766) or ws://host[:port][/] (plain, default 8765) -> parts.
// Nullopt if malformed. See nightstand-voice docs/protocol.md, "TLS and the certificate pin".
struct VoiceUrl {
  std::string host;
  uint16_t port = 8766;
  bool tls = true;
};
std::optional<VoiceUrl> parse_voice_url(std::string_view url);

// The live voice server's certificate pin: the SHA-256 of its certificate (DER), 64 lowercase hex digits.
// Used for a wss:// server when the settings leave the pin blank. Not secret.
inline constexpr const char* kVoiceDefaultPin = "577fea773c74f5fa9ee89f43b9c62a610663e11d9745d66f7a3f0c8e9bb61578";

// A certificate pin as 64 lowercase hex digits; accepts AB:CD:... (as browsers and `voice-server tls` print
// it), spaces, either case and a "sha256:" prefix. Nullopt if it isn't 32 bytes of hex.
std::optional<std::string> normalize_voice_pin(std::string_view pin);

// The screen's hello, sent first on every connect: {"t":"hello","proto":{"major":1,"minor":0},"fw":"..."}. A
// screen that speaks screen protocol 2 (core/p2.h) adds "caps":{"screen":"2.0"}; the server then sends that
// protocol in binary frames on this link (and stops 1.0 on MQTT for the screen once it answers).
std::string voice_hello(std::string_view fw, bool screen_p2 = false);
// The same with the board (Homespeak 1.3's optional `board`), for a build that says it from its first release (the
// Raspberry Pi app). A screen's size and caps names go in its protocol 2 hello (core/p2.h), not here: on a screen link
// caps.screen is the protocol string.
std::string voice_hello(std::string_view fw, bool screen_p2, std::string_view board);
