// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// board/pair_link.h on Linux (docs/pairing.md): finds Homespeak through its advert (or the typed URL), reads its
// certificate, checks it against the advert's pin (or the typed one), and opens wss://<server>/v1/pair pinned to
// exactly that certificate. On its own thread; the main loop reads the messages through pair_loop.
#include "board/pair_link.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>

#include "board/discovery.h"
#include "board/resolve.h"
#include "core/pairing.h"
#include "core/voice_state.h"
#include "linux/sys.h"
#include "linux/wss.h"

namespace {

constexpr size_t kMaxInbound = 16;
constexpr uint32_t kSearchEveryMs = 5000;
constexpr uint32_t kRetryMs = 30000;  // after no answer or a bad pin: Homespeak allows 5 new pair links in 10 minutes

std::mutex g_mu;
std::deque<std::string> g_in;  // under g_mu
PairServer g_server;           // under g_mu
std::string g_hello;
std::string g_typed_url, g_typed_pin, g_typed_name;
std::atomic<PairPhase> g_phase{PairPhase::Searching};
std::atomic<bool> g_pause{false};
std::atomic<bool> g_retry{false};

void set_phase(PairPhase p) { g_phase = p; }
void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// Finds the server and reads its certificate. True with g_server set and its pin checked.
bool find_server() {
  PairServer s;
  std::string want_pin;
  if (!g_typed_url.empty()) {
    const auto url = parse_voice_url(g_typed_url);
    if (!url) return false;
    if (!resolve_host(url->host, &s.host)) {
      logf("[pair] %s doesn't resolve", url->host.c_str());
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
    logf("[pair] found \"%s\" at %s:%u, pin %s", a.name.c_str(), a.host.c_str(), a.port, a.pin16.c_str());
    s.host = a.host;
    s.port = a.port;
    s.name = a.name;
    want_pin = g_typed_pin.empty() ? a.pin16 : g_typed_pin;
  }
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_server = s;
  }
  set_phase(PairPhase::Connecting);
  std::string sha;
  if (!fetch_server_certificate(s.host, s.port, &sha, nullptr)) {
    logf("[pair] can't reach %s:%u over TLS", s.host.c_str(), s.port);
    set_phase(PairPhase::Unreachable);
    return false;
  }
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_server.sha256 = sha;
  }
  if (!want_pin.empty() && !pin_matches(sha, want_pin)) {
    logf("[pair] the certificate at %s:%u (sha256 %s) isn't the one %s names; not pairing", s.host.c_str(), s.port,
         sha.c_str(), s.typed ? "the typed pin" : "the advert");
    set_phase(PairPhase::BadPin);
    return false;
  }
  logf("[pair] certificate sha256 %s%s", sha.c_str(),
       want_pin.empty() ? " (trust on first use: confirm its pin on Homespeak's Devices page)" : ", as named");
  return true;
}

void pair_thread() {
  WsClient ws;
  uint32_t next_try = 0;
  for (;;) {
    if (g_retry.exchange(false)) {
      ws.close();
      g_pause = false;
      next_try = 0;
      set_phase(g_typed_url.empty() ? PairPhase::Searching : PairPhase::Connecting);
    }
    if (g_pause) {
      ws.close();
      set_phase(PairPhase::Paused);
      sleep_ms(200);
      continue;
    }
    if (!ws.up()) {
      if (static_cast<int32_t>(millis() - next_try) < 0) {
        sleep_ms(200);
        continue;
      }
      if (g_phase == PairPhase::Linked) {
        logf("[pair] link closed");
        set_phase(PairPhase::Unreachable);
      }
      if (!find_server()) {
        next_try = millis() + (g_phase.load() == PairPhase::Searching ? kSearchEveryMs : kRetryMs);
        continue;
      }
      const PairServer s = pair_server();
      int status = 0;
      TlsConn::Result res = TlsConn::Result::Ok;
      std::string err;
      // Pinned to the certificate just read and checked: the same one, or no link.
      if (!ws.open(s.host, s.port, s.sha256, "/v1/pair", "", 15000, &status, &res, &err)) {
        logf("[pair] pair link to %s:%u failed: %s", s.host.c_str(), s.port, err.c_str());
        set_phase(res == TlsConn::Result::PinMismatch ? PairPhase::BadPin : PairPhase::Unreachable);
        next_try = millis() + kRetryMs;
        continue;
      }
      logf("[pair] linked; sending hello");
      set_phase(PairPhase::Linked);
      ws.send_text(g_hello);
      continue;
    }
    std::vector<WsClient::Message> in;
    if (!ws.poll(50, &in)) {
      next_try = millis() + kRetryMs;
    }
    for (auto& m : in) {
      if (m.binary) continue;
      if (m.data.find("\"t\":\"ping\"") != std::string::npos) {
        ws.send_text("{\"t\":\"pong\"}");
        continue;
      }
      std::lock_guard<std::mutex> lock(g_mu);
      if (g_in.size() >= kMaxInbound) g_in.pop_front();
      g_in.push_back(std::move(m.data));
    }
  }
}

}  // namespace

void pair_begin(const PanelConfig& cfg, const std::string& hello) {
  g_hello = hello;
  if (!cfg.voice_pin.empty()) {
    const auto pin = normalize_voice_pin(cfg.voice_pin);
    if (!pin) {
      // A pin that doesn't read is never trust on first use: nothing is paired until server.conf is fixed.
      logf("[pair] server.conf's pin isn't a SHA-256 (64 hex digits): not pairing");
      g_phase = PairPhase::BadPin;
      return;
    }
    g_typed_pin = *pin;
  }
  if (link_plan(cfg) == LinkPlan::PairAgain) {
    g_typed_url = cfg.paired.url;
    g_typed_pin = cfg.paired.pin;
    g_typed_name = cfg.paired.name;
    g_phase = PairPhase::Connecting;
    logf("[pair] pairing again with %s at %s, only with pin %s", g_typed_name.c_str(), g_typed_url.c_str(),
         g_typed_pin.c_str());
  } else if (link_plan(cfg) == LinkPlan::PairTyped) {
    g_typed_url = cfg.voice_url;
    g_phase = PairPhase::Connecting;
    logf("[pair] pairing with the typed server %s%s", g_typed_url.c_str(),
         g_typed_pin.empty() ? " (no pin typed: trust on first use)" : "");
  } else {
    logf("[pair] looking for Homespeak (_homespeak._tcp over mDNS)%s",
         g_typed_pin.empty() ? "" : ", only with the typed pin");
  }
  std::thread(pair_thread).detach();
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
