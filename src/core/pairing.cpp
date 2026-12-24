// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/pairing.h"

#include <ArduinoJson.h>

#include "core/panel_config.h"
#include "core/voice_state.h"

namespace {

bool is_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

bool all_digits(std::string_view s) {
  for (char c : s) {
    if (c < '0' || c > '9') return false;
  }
  return true;
}

}  // namespace

std::optional<std::string> normalize_pin_prefix(std::string_view pin) {
  std::string out;
  for (char c : pin) {
    if (c == ':' || c == ' ' || c == '\t') continue;
    if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    if (!is_hex(c)) return std::nullopt;
    out += c;
  }
  if (out.size() != 16 && out.size() != 64) return std::nullopt;
  return out;
}

std::optional<HomespeakAdvert> parse_advert(std::string_view host, uint16_t port, std::string_view v,
                                            std::string_view pin, std::string_view name) {
  if (v != "1" || host.empty() || port == 0) return std::nullopt;
  const auto p = normalize_pin_prefix(pin);
  if (!p || p->size() != 16) return std::nullopt;
  HomespeakAdvert a;
  a.host = std::string(host);
  a.port = port;
  a.pin16 = *p;
  a.name = name.empty() ? std::string("Homespeak") : std::string(name.substr(0, 40));
  return a;
}

bool pin_matches(std::string_view sha256_hex, std::string_view want) {
  const auto w = normalize_pin_prefix(want);
  if (!w || sha256_hex.size() != 64) return false;
  return sha256_hex.substr(0, w->size()) == *w;
}

std::string short_pin_display(std::string_view pin) {
  const auto p = normalize_pin_prefix(pin);
  if (!p) return std::string();
  std::string out;
  for (size_t i = 0; i < 16; i += 4) {
    if (!out.empty()) out += ' ';
    out += p->substr(i, 4);
  }
  return out;
}

std::string device_id_from_mac(const uint8_t mac[6], std::string_view prefix) {
  static const char kHex[] = "0123456789abcdef";
  std::string id(prefix);
  for (int i = 3; i < 6; ++i) {
    id += kHex[mac[i] >> 4];
    id += kHex[mac[i] & 0xF];
  }
  return id;
}

std::string pair_hello(std::string_view fw, std::string_view device_id, std::string_view model) {
  JsonDocument doc;
  doc["t"] = "hello";
  doc["proto"]["major"] = kVoiceProtoMajor;
  doc["proto"]["minor"] = kVoiceProtoMinor;
  doc["hw"] = device_id;
  doc["kind"] = "display";
  doc["fw"] = fw;
  doc["name"] = device_id.substr(0, 40);
  if (!model.empty()) doc["model"] = model;
  std::string out;
  serializeJson(doc, out);
  return out;
}

PairMessage parse_pair_message(std::string_view json) {
  PairMessage m;
  JsonDocument doc;
  if (deserializeJson(doc, json.data(), json.size()) || !doc.is<JsonObject>()) return m;
  const std::string_view t = doc["t"] | "";
  if (t == "pair.code") {
    const std::string code = doc["code"] | "";
    const auto pin = normalize_pin_prefix(doc["pin"] | "");
    if (code.size() != 6 || !all_digits(code) || !pin) return m;
    m.kind = PairMessage::Kind::Code;
    m.code = code;
    m.pin = pin->substr(0, 16);
    m.expires_s = doc["expires_in"] | 600u;
  } else if (t == "pair.ok") {
    const std::string token = doc["token"] | "";
    const auto pin = normalize_pin_prefix(doc["pin"] | "");
    if (token.empty() || token.size() > 128 || !pin || pin->size() != 64) return m;
    m.kind = PairMessage::Kind::Ok;
    m.token = token;
    m.pin = *pin;
    m.device = doc["device"] | "";
    m.screen = doc["screen"] | "";
  } else if (t == "pair.rejected") {
    m.kind = PairMessage::Kind::Rejected;
  } else if (t == "pair.expired") {
    m.kind = PairMessage::Kind::Expired;
  } else if (t == "pair.refused") {
    m.kind = PairMessage::Kind::Refused;
    m.reason = doc["reason"] | "";
  }
  return m;
}

bool pair_again_target(const PairedServer& p) {
  if (!p.token.empty()) return false;
  PairedServer with_token = p;
  with_token.token = "x";
  return paired_valid(with_token);  // the same checks on the address and the full pin
}

LinkPlan link_plan(const PanelConfig& c) {
  if (!c.voice_url.empty() && !c.voice_token.empty()) return LinkPlan::Typed;
  if (paired_valid(c.paired)) return LinkPlan::Paired;
  if (config_complete(c)) return LinkPlan::None;  // an MQTT screen with no voice link: unchanged
  if (!c.voice_url.empty()) return LinkPlan::PairTyped;
  if (pair_again_target(c.paired)) return LinkPlan::PairAgain;
  return LinkPlan::Discover;
}

bool plan_runs_panel(const PanelConfig& c) {
  const LinkPlan p = link_plan(c);
  return config_complete(c) || p == LinkPlan::Typed || p == LinkPlan::Paired;
}

bool disconnect_is_unauthorized(std::string_view reason) {
  static constexpr std::string_view kTail = "HTTP 401";
  return reason.size() >= kTail.size() && reason.substr(reason.size() - kTail.size()) == kTail;
}

std::string homespeak_url(std::string_view host, uint16_t port) {
  return "wss://" + std::string(host) + ":" + std::to_string(port);
}

std::optional<VoiceLinkSettings> voice_link_settings(const PanelConfig& c) {
  VoiceLinkSettings s;
  const LinkPlan plan = link_plan(c);
  if (plan == LinkPlan::Typed) {
    const auto url = parse_voice_url(c.voice_url);
    if (!url) return std::nullopt;
    if (url->tls) {
      const auto pin = voice_pin_for(c);
      if (!pin) return std::nullopt;
      s.pin = *pin;
    }
    s.url = c.voice_url;
    s.token = c.voice_token;
    return s;
  }
  if (plan == LinkPlan::Paired) {
    s.url = c.paired.url;
    s.token = c.paired.token;
    s.pin = c.paired.pin;
    s.paired = true;
    return s;
  }
  return std::nullopt;
}
