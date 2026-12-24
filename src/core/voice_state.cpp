// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/voice_state.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

std::string str(JsonVariantConst v) {
  const char* s = v.as<const char*>();
  return s ? s : "";
}

VoicePhase parse_phase(const std::string& p) {
  if (p == "listening") return VoicePhase::Listening;
  if (p == "thinking") return VoicePhase::Thinking;
  if (p == "speaking") return VoicePhase::Speaking;
  return VoicePhase::Idle;
}

std::string escape(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char buf[8];
      snprintf(buf, sizeof(buf), "\\u%04x", c);
      out += buf;
    } else {
      out += c;
    }
  }
  return out;
}

// A list of strings (or one string), empty items dropped, at most `most`.
std::vector<std::string> str_list(JsonVariantConst v, size_t most) {
  std::vector<std::string> out;
  if (v.is<const char*>()) {
    if (!str(v).empty()) out.push_back(str(v));
    return out;
  }
  for (JsonVariantConst x : v.as<JsonArrayConst>()) {
    if (out.size() >= most) break;
    std::string s = str(x);
    if (!s.empty()) out.push_back(std::move(s));
  }
  return out;
}

}  // namespace

bool VoiceState::apply(std::string_view json, uint32_t now_ms) {
  JsonDocument doc;
  if (deserializeJson(doc, json.data(), json.size())) return false;
  const std::string t = str(doc["t"]);
  if (t.empty()) return false;

  if (t == "hello") {
    voice_ = false;  // a new session: a voice screen gets its satellite message right after
    notices_.clear();  // the server sends again what is up
    if (doc["proto"]["major"].is<int>()) server_major_ = doc["proto"]["major"].as<int>();
    if (doc["server_time"].is<double>()) {
      have_clock_ = true;
      clock_base_s_ = doc["server_time"].as<double>();
      clock_base_ms_ = now_ms;
    }
  } else if (t == "satellite") {
    voice_ = true;
    satellite_ = doc["online"].as<bool>();
    if (!satellite_ && phase_ != VoicePhase::Idle) {
      phase_ = VoicePhase::Idle;
      idle_since_ms_ = now_ms;
      turn_ended(now_ms);
    }
  } else if (t == "mute") {
    mute_ = doc["state"].as<bool>();
    screen_mute_ = doc["screen"].is<bool>() ? doc["screen"].as<bool>() : false;  // 1.1; a 1.0 server never has it
  } else if (t == "state") {
    const VoicePhase p = parse_phase(str(doc["phase"]));
    const bool fu = doc["follow_up"].as<bool>();
    if (p != VoicePhase::Idle && phase_ == VoicePhase::Idle) {
      // A new turn: clear the last one's text and show the overlay again.
      heard_.clear();
      reply_.clear();
      error_.clear();
      refused_.clear();
      recipe_ = VoiceRecipe();
      have_prev_ = false;
      reply_final_ = false;
      dismissed_ = false;
      touched_ = false;
      level_db_ = -90.f;
      alert_turn_ = false;
      overflow_ = false;
      pending_hold_ = false;
      ++exchange_;
    }
    if (doc["alert"].as<bool>()) alert_turn_ = true;
    if (p == VoicePhase::Speaking && phase_ != VoicePhase::Speaking) speaking_since_ms_ = now_ms;
    if (p == VoicePhase::Listening && fu && !follow_up_) level_db_ = -90.f;
    const bool ended = p == VoicePhase::Idle && phase_ != VoicePhase::Idle;
    if (ended) idle_since_ms_ = now_ms;
    phase_ = p;
    follow_up_ = fu;
    if (ended) turn_ended(now_ms);
  } else if (t == "level") {
    const float db = doc["db"].as<float>();
    if (std::fabs(db - level_db_) < 0.5f) return false;
    level_db_ = db;
  } else if (t == "heard") {
    std::string text = str(doc["text"]);
    if (reply_final_ || !recipe_.empty()) {
      // The answer is up. Only words replace it: noise that opened the follow-up window, where the server's
      // speech-to-text heard nothing, sends an empty `heard` (then an empty final reply), and the answer stays.
      if (text.empty()) return false;
      // The first words of a follow-up: the last answer goes (held, if it is instructions). It's kept, so it
      // comes back if this exchange ends up hearing nothing after all.
      have_prev_ = false;
      if (!alert_turn_ && !dismissed_ && reply_is_long()) {
        hold_reply(now_ms);
      } else {
        have_prev_ = true;
        prev_heard_ = heard_;
        prev_reply_ = reply_;
        prev_refused_ = refused_;
        prev_recipe_ = recipe_;
      }
      reply_.clear();
      refused_.clear();
      recipe_ = VoiceRecipe();
      reply_final_ = false;
      overflow_ = false;
      ++exchange_;
    }
    heard_ = std::move(text);
  } else if (t == "reply") {
    std::string text = str(doc["text"]);
    if (text.empty() && reply_final_) return false;  // nothing new heard since the answer: it stays
    if (text.empty() && heard_.empty() && have_prev_) {
      restore_prev();  // a follow-up that heard nothing after all: the last answer comes back
    } else {
      if (!text.empty()) have_prev_ = false;
      reply_ = std::move(text);
      reply_final_ = doc["final"].as<bool>();
    }
    if (phase_ == VoicePhase::Idle) pending_hold_ = false;  // said outside a turn (a reminder): never held
  } else if (t == "recipe") {
    VoiceRecipe r;
    r.title = str(doc["title"]);
    r.serves = str(doc["serves"]);
    r.time = str(doc["time"]);
    r.ingredients = str_list(doc["ingredients"], VoiceRecipe::kMaxIngredients);
    r.steps = str_list(doc["steps"], VoiceRecipe::kMaxSteps);
    if (r.empty()) return false;
    if (r.title.empty()) r.title = "Recipe";
    recipe_ = std::move(r);
    have_prev_ = false;
    if (phase_ == VoicePhase::Idle) {  // outside a turn (the server doesn't, but): straight to the screen, held
      heard_.clear();
      reply_.clear();
      refused_.clear();
      dismissed_ = false;
      hold_reply(now_ms);
    }
  } else if (t == "close") {
    close_held();  // "close" / "done" said while a held reply is up (the server sends it only then)
  } else if (t == "timers") {
    timers_.clear();
    for (JsonVariantConst v : doc["list"].as<JsonArrayConst>()) {
      VoiceTimer tm;
      tm.id = str(v["id"]);
      tm.label = str(v["label"]);
      if (v["kind"].is<const char*>()) tm.kind = str(v["kind"]);
      tm.name = str(v["name"]);
      tm.clock = str(v["clock"]);
      tm.duration_s = v["duration_s"].as<double>();
      tm.ends_at = v["ends_at"].as<double>();
      tm.ringing = v["ringing"].as<bool>();
      if (!tm.id.empty()) timers_.push_back(tm);
    }
  } else if (t == "notice") {
    VoiceNotice n;
    n.id = str(doc["id"]);
    if (n.id.empty()) return false;
    n.kind = str(doc["kind"]);
    n.severity = doc["severity"].is<const char*>() ? str(doc["severity"]) : "normal";
    n.title = str(doc["title"]);
    n.text = str(doc["text"]);
    n.icon = str(doc["icon"]);
    n.category = str(doc["category"]);
    n.source = str(doc["source"]);
    n.ack = str(doc["ack"]);
    n.expires_at = doc["expires_at"].as<double>();
    n.show = str(doc["show"]);
    n.show_s = doc["show_s"].is<int>() ? doc["show_s"].as<int>() : 0;
    if (n.show_s < 0 || n.show_s > 60) n.show_s = 0;
    auto it = std::find_if(notices_.begin(), notices_.end(), [&](const VoiceNotice& x) { return x.id == n.id; });
    if (it != notices_.end()) {
      *it = n;
    } else {
      notices_.push_back(n);
    }
  } else if (t == "show" || t == "hide") {
    VoiceViewRequest r;
    r.view = str(doc["view"]);
    if (r.view.empty()) return false;
    r.focus = str(doc["focus"]);
    r.reason = str(doc["reason"]);
    r.show = t == "show";
    if (view_requests_.size() >= 4) view_requests_.erase(view_requests_.begin());
    view_requests_.push_back(std::move(r));
  } else if (t == "notice.close") {
    drop_notice(str(doc["id"]));
  } else if (t == "rings") {
    have_rings_ = true;
    rings_.clear();
    for (JsonVariantConst v : doc["list"].as<JsonArrayConst>()) {
      VoiceRing r;
      r.id = str(v["id"]);
      r.kind = v["kind"].is<const char*>() ? str(v["kind"]) : "timer";
      r.name = str(v["name"]);
      r.label = str(v["label"]);
      r.clock = str(v["clock"]);
      r.device = str(v["device"]);
      r.room = str(v["room"]);
      r.duration_s = v["duration_s"].as<double>();
      r.ends_at = v["ends_at"].as<double>();
      if (!r.id.empty()) rings_.push_back(r);
    }
  } else if (t == "sounds") {
    catalog_.clear();
    for (JsonVariantConst v : doc["catalog"].as<JsonArrayConst>()) {
      VoiceSound s;
      s.id = str(v["id"]);
      s.display = str(v["display"]);
      s.icon = str(v["icon"]);
      s.offline = v["offline"].as<bool>();
      if (!s.id.empty()) catalog_.push_back(s);
    }
    default_ = str(doc["default"]);
    last_ = str(doc["last"]);
  } else if (t == "sound") {
    sound_.playing = doc["playing"].as<bool>();
    if (!doc["sound"].isNull()) sound_.sound = str(doc["sound"]);
    if (!doc["volume"].isNull()) sound_.volume = doc["volume"].as<int>();
    sound_.ends_at = doc["ends_at"].is<double>() ? std::optional<double>(doc["ends_at"].as<double>()) : std::nullopt;
    if (sound_.playing && !sound_.sound.empty()) last_ = sound_.sound;
  } else if (t == "refused") {
    refused_ = str(doc["text"]);
  } else if (t == "error") {
    error_ = str(doc["message"]);
  } else {
    return false;  // ping and anything new: nothing shown changes
  }
  ++rev_;
  return true;
}

void VoiceState::set_link(bool up, uint32_t now_ms) {
  if (up == link_) return;
  link_ = up;
  if (!up) {
    satellite_ = false;
    follow_up_ = false;
    if (phase_ != VoicePhase::Idle) {
      idle_since_ms_ = now_ms;
      phase_ = VoicePhase::Idle;
      turn_ended(now_ms);  // a reply being read is held through a server restart
    }
    dismissed_ = true;
    rings_.clear();  // other devices' rings are only known over the link; this device's own timers stay (they ring offline)
  }
  ++rev_;
}

bool VoiceState::overlay_visible(uint32_t now_ms) const { return turn_visible(now_ms) || held(now_ms); }

bool VoiceState::turn_visible(uint32_t now_ms) const {
  if (dismissed_) return false;
  if (phase_ != VoicePhase::Idle) return true;
  if (heard_.empty() && reply_.empty() && error_.empty() && refused_.empty() && recipe_.empty()) return false;
  uint32_t since = now_ms - idle_since_ms_;
  if (touched_ && now_ms - touch_ms_ < since) since = now_ms - touch_ms_;
  return since < linger_ms();
}

void VoiceState::touch(uint32_t now_ms) {
  touched_ = true;
  touch_ms_ = now_ms;
  if (held(now_ms)) hold_touch_ms_ = now_ms;
}

// The turn is over (idle, the satellite or the link went). A long reply is held; any other reply replaces
// a held one; a turn with nothing to show ("stop", "never mind", a timeout) goes straight back to it.
void VoiceState::turn_ended(uint32_t now_ms) {
  pending_hold_ = false;
  if (alert_turn_) return;  // a ringing timer's announcement lingers as usual; a held reply stays
  // A follow-up that heard nothing (its words dropped, no reply): the answer before it comes back, and is held
  // or lingers as if the follow-up never happened.
  if (have_prev_ && heard_.empty() && reply_.empty() && recipe_.empty()) restore_prev();
  have_prev_ = false;
  const bool replied = (reply_final_ && !reply_.empty()) || !recipe_.empty();
  if (replied && !dismissed_) {
    if (reply_is_long()) {
      hold_reply(now_ms);
      return;
    }
    pending_hold_ = true;  // the final reply may not have been drawn and measured yet (note_overflow)
    hold_ = false;
    held_heard_.clear();
    held_reply_.clear();
    held_notice_.clear();
    held_recipe_ = VoiceRecipe();
  } else if (!replied && hold_ && refused_.empty() && error_.empty()) {
    heard_.clear();
    reply_.clear();
  }
}

void VoiceState::restore_prev() {
  heard_ = std::move(prev_heard_);
  reply_ = std::move(prev_reply_);
  refused_ = std::move(prev_refused_);
  recipe_ = std::move(prev_recipe_);
  prev_heard_.clear();
  prev_reply_.clear();
  prev_refused_.clear();
  prev_recipe_ = VoiceRecipe();
  have_prev_ = false;
  reply_final_ = true;
  overflow_ = false;  // measured again when it's drawn
}

void VoiceState::hold_reply(uint32_t now_ms) {
  held_heard_ = heard_;
  held_reply_ = reply_;
  held_notice_ = refused_;
  held_recipe_ = std::move(recipe_);
  recipe_ = VoiceRecipe();
  hold_ = true;
  hold_touch_ms_ = now_ms;
  pending_hold_ = false;
  heard_.clear();
  reply_.clear();
  refused_.clear();
  reply_final_ = false;
  overflow_ = false;
}

void VoiceState::note_overflow(bool overflows, uint32_t now_ms) {
  if (overflows == overflow_) return;
  overflow_ = overflows;
  if (overflows && pending_hold_ && phase_ == VoicePhase::Idle && !dismissed_ && reply_is_long()) {
    hold_reply(now_ms);
  }
  ++rev_;
}

bool VoiceState::reply_is_long() const {
  if (!recipe_.empty()) return true;
  return reply_final_ && !reply_.empty() && (overflow_ || voice_reply_is_steps(reply_));
}

bool VoiceState::held(uint32_t now_ms) const { return hold_ && now_ms - hold_touch_ms_ < kHoldMs; }

bool VoiceState::showing_held(uint32_t now_ms) const { return held(now_ms) && !turn_visible(now_ms); }

bool VoiceState::reading(uint32_t now_ms) const {
  return held(now_ms) || (turn_active() && !alert_turn_ && !dismissed_ && reply_is_long());
}

void VoiceState::close_held() {
  hold_ = false;
  held_heard_.clear();
  held_reply_.clear();
  held_notice_.clear();
  held_recipe_ = VoiceRecipe();
  pending_hold_ = false;
  dismissed_ = true;
  ++rev_;
}

bool voice_reply_is_steps(std::string_view text) {
  int steps = 0;
  size_t i = 0;
  while (i < text.size()) {
    size_t end = text.find('\n', i);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(i, end - i);
    i = end + 1;
    while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
    if (line.size() < 2) continue;
    bool step = false;
    if (line.front() == '-' || line.front() == '*') {
      step = line[1] == ' ';
    } else if (line.substr(0, 3) == "\xE2\x80\xA2") {  // a bullet
      step = true;
    } else {
      const bool word = line.size() > 5 && (line.substr(0, 5) == "Step " || line.substr(0, 5) == "step ");
      if (word) line.remove_prefix(5);
      size_t d = 0;
      while (d < line.size() && d < 3 && line[d] >= '0' && line[d] <= '9') ++d;
      step = d > 0 && (d == line.size() || line[d] == '.' || line[d] == ')' || line[d] == ':' || (word && line[d] == ' '));
    }
    if (step) ++steps;
  }
  return steps >= 2;
}

uint32_t VoiceState::linger_ms() const {
  const size_t chars = voice_utf8_length(reply_) + voice_utf8_length(refused_);
  const uint64_t read = static_cast<uint64_t>(chars) * kReadMsPerChar;
  return kLingerMs + static_cast<uint32_t>(read < kMaxReadMs ? read : kMaxReadMs);
}

size_t VoiceState::spoken_chars(uint32_t now_ms) const {
  if (phase_ != VoicePhase::Speaking) return 0;
  return static_cast<size_t>(static_cast<uint64_t>(now_ms - speaking_since_ms_) * kSpokenCharsPerSec / 1000);
}

size_t voice_utf8_length(std::string_view s) {
  size_t n = 0;
  for (char c : s) {
    if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n;
  }
  return n;
}

double VoiceState::server_now(uint32_t now_ms) const {
  if (!have_clock_) return 0;
  return clock_base_s_ + static_cast<double>(now_ms - clock_base_ms_) / 1000.0;
}

double VoiceState::remaining_s(double ends_at, uint32_t now_ms) const {
  if (!have_clock_) return 0;
  const double r = ends_at - server_now(now_ms);
  return r > 0 ? r : 0;
}

const VoiceSound* VoiceState::find_sound(const std::string& id) const {
  for (const auto& s : catalog_) {
    if (s.id == id) return &s;
  }
  return nullptr;
}

const VoiceSound* VoiceState::tile_sound() const {
  if (sound_.playing) {
    if (const VoiceSound* s = find_sound(sound_.sound)) return s;
  }
  if (const VoiceSound* s = find_sound(last_)) return s;
  if (const VoiceSound* s = find_sound(default_)) return s;
  return catalog_.empty() ? nullptr : &catalog_.front();
}

std::string voice_format_remaining(double seconds) {
  long s = static_cast<long>(std::ceil(seconds > 0 ? seconds : 0));
  char buf[16];
  if (s >= 3600) {
    snprintf(buf, sizeof(buf), "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
  } else {
    snprintf(buf, sizeof(buf), "%ld:%02ld", s / 60, s % 60);
  }
  return buf;
}

int voice_next_sleep_minutes(int current) {
  static const int kSteps[] = {0, 15, 30, 60, 90};
  for (int s : kSteps) {
    if (s > current) return s;
  }
  return 0;
}

std::string voice_msg(std::string_view t) { return "{\"t\":\"" + std::string(t) + "\"}"; }

std::string voice_msg_sound_play(const std::string& id) {
  return "{\"t\":\"sound.play\",\"sound\":\"" + escape(id) + "\"}";
}

std::string voice_msg_sound_volume(int level) {
  if (level < 0) level = 0;
  if (level > VoiceState::kMaxVolume) level = VoiceState::kMaxVolume;
  return "{\"t\":\"sound.volume\",\"level\":" + std::to_string(level) + "}";
}

std::string voice_msg_sound_minutes(int minutes) {
  return minutes > 0 ? "{\"t\":\"sound.minutes\",\"n\":" + std::to_string(minutes) + "}"
                     : std::string("{\"t\":\"sound.minutes\",\"n\":null}");
}

std::string voice_msg_timer_cancel(const std::string& id) {
  return "{\"t\":\"timer.cancel\",\"id\":\"" + escape(id) + "\"}";
}

std::string voice_msg_timer_stop(const std::vector<std::string>& ids) {
  std::string out = "{\"t\":\"timer.stop\",\"ids\":[";
  for (size_t i = 0; i < ids.size(); ++i) out += (i ? ",\"" : "\"") + escape(ids[i]) + "\"";
  return out + "]}";
}

std::string voice_msg_timer_extend(const std::string& id, int seconds) {
  return "{\"t\":\"timer.extend\",\"id\":\"" + escape(id) + "\",\"s\":" + std::to_string(seconds) + "}";
}

void VoiceState::drop_notice(const std::string& id) {
  notices_.erase(std::remove_if(notices_.begin(), notices_.end(), [&](const VoiceNotice& n) { return n.id == id; }),
                 notices_.end());
}

std::string voice_msg_notice_ack(const std::string& id) {
  return "{\"t\":\"notice.ack\",\"id\":\"" + escape(id) + "\"}";
}

std::string voice_msg_reading(bool on) {
  return on ? "{\"t\":\"reading\",\"on\":true}" : "{\"t\":\"reading\",\"on\":false}";
}

std::string voice_msg_view(const std::string& name, bool on) {
  JsonDocument doc;
  doc["t"] = "view";
  doc["name"] = name;
  doc["on"] = on;
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::string voice_msg_mute_set(bool on) {
  return on ? "{\"t\":\"mute.set\",\"state\":true}" : "{\"t\":\"mute.set\",\"state\":false}";
}

uint32_t voice_icon_cp(std::string_view name) {
  struct Entry {
    const char* name;
    uint32_t cp;
  };
  static const Entry kIcons[] = {
      {"mdi:waves", 0xF078D},     {"mdi:weather-pouring", 0xF0596}, {"mdi:wave", 0xF0F2E},
      {"mdi:fan", 0xF0210},       {"mdi:sine-wave", 0xF095B},       {"mdi:music-note", 0xF0388},
      {"mdi:weather-night", 0xF0594},
      // alerts (`notice` icons, #92): the ones automations are likely to send; anything else gets the
      // severity's own icon
      {"mdi:alert", 0xF0026},             {"mdi:alert-circle", 0xF0028},    {"mdi:alert-octagon", 0xF0029},
      {"mdi:information", 0xF02FC},       {"mdi:information-outline", 0xF02FD},
      {"mdi:weather-windy", 0xF059D},     {"mdi:weather-lightning", 0xF0593}, {"mdi:weather-snowy-heavy", 0xF0F36},
      {"mdi:weather-hurricane", 0xF0898}, {"mdi:weather-tornado", 0xF0F38}, {"mdi:fire", 0xF0238},
      {"mdi:smoke-detector-alert", 0xF192E}, {"mdi:smoke-detector", 0xF0392}, {"mdi:molecule-co", 0xF12FE},
      {"mdi:water-alert", 0xF1502},       {"mdi:home-flood", 0xF0EFA},      {"mdi:thermometer-alert", 0xF0E01},
      {"mdi:thermometer", 0xF050F},       {"mdi:snowflake-alert", 0xF0F29}, {"mdi:garage-open", 0xF06DA},
      {"mdi:garage-alert", 0xF0872},      {"mdi:door-open", 0xF081C},       {"mdi:lock-open-alert", 0xF139B},
      {"mdi:shield-alert", 0xF0ECC},      {"mdi:car", 0xF010B},             {"mdi:package-variant", 0xF03D6},
      {"mdi:doorbell", 0xF12E6},          {"mdi:bell", 0xF009A},            {"mdi:washing-machine", 0xF072A},
      {"mdi:dishwasher", 0xF0AAC},        {"mdi:trash-can", 0xF0A79},       {"mdi:battery-alert", 0xF0083},
      {"mdi:power-plug-off", 0xF06A6},    {"mdi:wifi-off", 0xF05AA},        {"mdi:flash-alert", 0xF0EF7},
      {"mdi:calendar-clock", 0xF00F0},
      // banners (#185): the office frame's BirdNET and Orca Watch lines (full icon font only; not in mdi_subset)
      {"mdi:bird", 0xF15C6},              {"mdi:dolphin", 0xF18B4},
  };
  for (const auto& e : kIcons) {
    if (name == e.name) return e.cp;
  }
  return 0;
}

std::optional<VoiceUrl> parse_voice_url(std::string_view url) {
  VoiceUrl u;
  std::string_view rest;
  if (url.substr(0, 6) == "wss://") {
    rest = url.substr(6);
  } else if (url.substr(0, 5) == "ws://") {
    rest = url.substr(5);
    u.tls = false;
    u.port = 8765;
  } else {
    return std::nullopt;
  }
  if (!rest.empty() && rest.back() == '/') rest.remove_suffix(1);
  if (rest.empty() || rest.find('/') != std::string_view::npos || rest.find('@') != std::string_view::npos) {
    return std::nullopt;
  }
  const size_t colon = rest.rfind(':');
  std::string_view host = rest;
  if (colon != std::string_view::npos) {
    host = rest.substr(0, colon);
    const std::string_view port = rest.substr(colon + 1);
    if (port.empty() || port.size() > 5) return std::nullopt;
    long p = 0;
    for (char c : port) {
      if (c < '0' || c > '9') return std::nullopt;
      p = p * 10 + (c - '0');
    }
    if (p < 1 || p > 65535) return std::nullopt;
    u.port = static_cast<uint16_t>(p);
  }
  if (host.empty() || host.size() > 253) return std::nullopt;
  for (char c : host) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                    c == '-';
    if (!ok) return std::nullopt;
  }
  u.host = std::string(host);
  return u;
}

std::optional<std::string> normalize_voice_pin(std::string_view pin) {
  while (!pin.empty() && (pin.front() == ' ' || pin.front() == '\t')) pin.remove_prefix(1);
  if (pin.size() >= 7) {
    std::string head(pin.substr(0, 7));
    for (char& c : head) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    if (head == "sha256:") pin.remove_prefix(7);
  }
  std::string out;
  for (char c : pin) {
    if (c == ':' || c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return std::nullopt;
    out += c;
  }
  if (out.size() != 64) return std::nullopt;
  return out;
}

std::string voice_hello(std::string_view fw, bool screen_p2) {
  JsonDocument doc;
  doc["t"] = "hello";
  doc["proto"]["major"] = kVoiceProtoMajor;
  doc["proto"]["minor"] = kVoiceProtoMinor;
  doc["fw"] = fw;
  if (screen_p2) doc["caps"]["screen"] = "2.0";
  std::string out;
  serializeJson(doc, out);
  return out;
}

std::string voice_hello(std::string_view fw, bool screen_p2, std::string_view board) {
  JsonDocument doc;
  doc["t"] = "hello";
  doc["proto"]["major"] = kVoiceProtoMajor;
  doc["proto"]["minor"] = kVoiceProtoMinor;
  doc["fw"] = fw;
  if (!board.empty()) doc["board"] = board;
  if (screen_p2) doc["caps"]["screen"] = "2.0";
  std::string out;
  serializeJson(doc, out);
  return out;
}
