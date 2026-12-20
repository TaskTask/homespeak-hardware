// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/pair_link.h"

// Not in a build without pairing (NS_NO_PAIRING, core/panel_config.h kHasPairing): nothing calls it there.
#if !defined(NS_NO_PAIRING) || defined(NS_P2_ONLY)

#include <Arduino.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <freertos/idf_additions.h>

#include <atomic>
#include <deque>
#include <mutex>

#include "board/discovery.h"
#include "board/resolve.h"
#include "core/pairing.h"
#include "core/voice_state.h"

namespace {

constexpr size_t kMaxInbound = 8;
constexpr uint32_t kSearchEveryMs = 5000;
constexpr uint32_t kRetryMs = 30000;  // after no answer or a bad pin: Homespeak allows 5 new pair links in 10 minutes

WebSocketsClient g_ws;
std::mutex g_mu;
std::deque<std::string> g_in;  // under g_mu
PairServer g_server;           // under g_mu
std::string g_ca_pem;          // the pair link's only trust anchor (WebSocketsClient keeps the pointer)
std::string g_hello;
// PairTyped: the typed server. g_typed_pin: a pin typed under Advanced (64 hex), for a typed server or for discovery,
// where only an advert with that pin is taken; empty: trust on first use.
std::string g_typed_url, g_typed_pin, g_typed_name;  // the name: a kept pairing's server (PairAgain)
std::atomic<PairPhase> g_phase{PairPhase::Searching};
std::atomic<bool> g_pause{false};
std::atomic<bool> g_retry{false};
bool g_started = false;  // task only

void set_phase(PairPhase p) { g_phase = p; }

void on_event(WStype_t type, uint8_t* payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED:
      Serial.println("[pair] linked; sending hello");
      set_phase(PairPhase::Linked);
      g_ws.sendTXT(g_hello.c_str(), g_hello.size());
      break;
    case WStype_DISCONNECTED:
      if (g_phase == PairPhase::Linked) {
        Serial.println("[pair] link closed");
        set_phase(PairPhase::Unreachable);
      }
      break;
    case WStype_TEXT: {
      std::string_view m(reinterpret_cast<const char*>(payload), len);
      if (m.find("\"t\":\"ping\"") != std::string_view::npos) {
        g_ws.sendTXT("{\"t\":\"pong\"}");
        break;
      }
      std::lock_guard<std::mutex> lock(g_mu);
      if (g_in.size() >= kMaxInbound) g_in.pop_front();
      g_in.emplace_back(m);
      break;
    }
    default:
      break;
  }
}

// Finds the server and reads its certificate. True with g_server and g_ca_pem set and the pin checked.
bool find_server() {
  PairServer s;
  std::string want_pin;
  if (!g_typed_url.empty()) {
    const auto url = parse_voice_url(g_typed_url);
    if (!url) return false;
    if (!resolve_host(url->host, &s.host)) {
      Serial.printf("[pair] %s doesn't resolve\n", url->host.c_str());
      set_phase(PairPhase::Unreachable);
      return false;
    }
    s.port = url->port;
    s.name = g_typed_name.empty() ? url->host : g_typed_name;
    s.typed = true;
    want_pin = g_typed_pin;
  } else {
    set_phase(PairPhase::Searching);
    HomespeakAdvert a;
    if (!discover_homespeak(&a, g_typed_pin)) return false;
    Serial.printf("[pair] found \"%s\" at %s:%u, pin %s\n", a.name.c_str(), a.host.c_str(), a.port, a.pin16.c_str());
    s.host = a.host;
    s.port = a.port;
    s.name = a.name;
    want_pin = g_typed_pin.empty() ? a.pin16 : g_typed_pin;  // a typed pin is the stricter check: all 64 digits
  }
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_server = s;
  }
  set_phase(PairPhase::Connecting);
  std::string sha, pem;
  if (!fetch_server_certificate(s.host, s.port, &sha, &pem)) {
    Serial.printf("[pair] can't reach %s:%u over TLS\n", s.host.c_str(), s.port);
    set_phase(PairPhase::Unreachable);
    return false;
  }
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_server.sha256 = sha;
  }
  if (!want_pin.empty() && !pin_matches(sha, want_pin)) {
    Serial.printf("[pair] the certificate at %s:%u (sha256 %s) isn't the one %s names; not pairing\n", s.host.c_str(),
                  s.port, sha.c_str(), s.typed ? "the typed pin" : "the advert");
    set_phase(PairPhase::BadPin);
    return false;
  }
  Serial.printf("[pair] certificate sha256 %s%s\n", sha.c_str(),
                want_pin.empty() ? " (trust on first use: confirm its pin on Homespeak's Devices page)" : ", as named");
  g_ca_pem = pem;
  return true;
}

void pair_task(void*) {
  uint32_t next_try = 0;
  for (;;) {
    if (g_retry.exchange(false)) {
      if (g_started) g_ws.disconnect();
      g_started = false;
      g_pause = false;
      next_try = 0;
      set_phase(g_typed_url.empty() ? PairPhase::Searching : PairPhase::Connecting);
    }
    if (g_pause) {
      if (g_started) {
        g_ws.disconnect();
        g_started = false;
      }
      set_phase(PairPhase::Paused);
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    if (WiFi.status() != WL_CONNECTED) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!g_started) {
      if (static_cast<int32_t>(millis() - next_try) < 0) {
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
      if (!find_server()) {
        const PairPhase p = g_phase.load();
        next_try = millis() + (p == PairPhase::Searching ? kSearchEveryMs : kRetryMs);
        continue;
      }
      const PairServer s = pair_server();
      g_ws.beginSslWithCA(s.host.c_str(), s.port, "/v1/pair", g_ca_pem.c_str());
      g_ws.onEvent(on_event);
      g_ws.setReconnectInterval(kRetryMs);
      g_started = true;
    }
    g_ws.loop();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

}  // namespace

void pair_begin(const PanelConfig& cfg, const std::string& hello) {
  g_hello = hello;
  if (!cfg.voice_pin.empty()) {
    const auto pin = normalize_voice_pin(cfg.voice_pin);
    if (pin) g_typed_pin = *pin;
  }
  if (link_plan(cfg) == LinkPlan::PairAgain) {
    // Its token was refused: the same server and only the same certificate, so the person approving sees the pin
    // the screen already trusted.
    g_typed_url = cfg.paired.url;
    g_typed_pin = cfg.paired.pin;
    g_typed_name = cfg.paired.name;
    g_phase = PairPhase::Connecting;
    Serial.printf("[pair] pairing again with %s at %s, only with pin %s\n", g_typed_name.c_str(), g_typed_url.c_str(),
                  g_typed_pin.c_str());
  } else if (link_plan(cfg) == LinkPlan::PairTyped) {
    g_typed_url = cfg.voice_url;
    g_phase = PairPhase::Connecting;
    Serial.printf("[pair] pairing with the typed server %s%s\n", g_typed_url.c_str(),
                  g_typed_pin.empty() ? " (no pin typed: trust on first use)" : "");
  } else {
    Serial.printf("[pair] looking for Homespeak (_homespeak._tcp over mDNS)%s\n",
                  g_typed_pin.empty() ? "" : ", only with the typed pin");
  }
  // The TLS handshake needs about 4 KB of stack, the mDNS query little; the stack is in PSRAM like the voice link's.
  if (xTaskCreatePinnedToCoreWithCaps(pair_task, "pair", 8192, nullptr, 1, nullptr, 0,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    Serial.println("[pair] no memory for the pair task");
  }
}

PairPhase pair_phase() { return g_phase.load(); }

PairServer pair_server() {
  std::lock_guard<std::mutex> lock(g_mu);
  return g_server;
}

void pair_loop(void (*on_message)(std::string_view)) {
  std::deque<std::string> in;
  {
    std::lock_guard<std::mutex> lock(g_mu);
    in.swap(g_in);
  }
  if (on_message == nullptr) return;
  for (const auto& m : in) on_message(m);
}

void pair_pause() { g_pause = true; }
void pair_retry() { g_retry = true; }

#endif
