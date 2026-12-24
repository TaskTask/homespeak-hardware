// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// board/voice_link.h on Linux: the screen's one link to Homespeak, wss://<server>/v1/screen?name=<device ID>, on its
// own thread so the UI loop never waits on the network. The same rules as the boards' (board/voice_link.cpp): the
// certificate pin is checked in the TLS handshake before the token is sent, a lost server is retried for ever with
// backoff and jitter (core/link_retry.h) and never restarts the app, the link counts as dead only after 45 s with
// nothing from the server (core/link_liveness.h), three 401s in a row mean the token was refused, and a paired
// screen follows Homespeak's advert to a new address only if the advert carries the same pin.
#include "board/voice_link.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>

#include "board/device_id.h"
#include "board/discovery.h"
#include "board/resolve.h"
#include "core/link_liveness.h"
#include "core/link_retry.h"
#include "core/pairing.h"
#include "core/screen.h"
#include "core/voice_state.h"
#include "linux/sys.h"
#include "linux/wss.h"

namespace {

constexpr size_t kMaxInbound = 64;
constexpr size_t kMaxOutbound = 32;
constexpr size_t kMaxBinIn = 64;
constexpr size_t kMaxBinOut = 32;
constexpr int kMismatchesToReport = 3;
constexpr int kRefusalsToReport = 3;

std::mutex g_mu;
std::deque<std::string> g_in, g_out, g_bin_in, g_bin_out;  // under g_mu
std::atomic<bool> g_up{false};
bool g_enabled = false;
bool g_seen_up = false;
bool g_screen_p2 = false;
std::atomic<bool> g_halt{false};
std::atomic<bool> g_stop{false};
std::atomic<bool> g_parked{false};
std::atomic<bool> g_pin_mismatch{false};
std::atomic<bool> g_token_refused{false};
std::string g_path, g_auth, g_fw, g_pin;
// The thread's: where it connects now. g_addr and g_port are read by voice_fetch_target only while the link is up
// (the thread doesn't change them then), under g_mu.
std::string g_host, g_addr, g_stored_host;
uint16_t g_port = 8766, g_stored_port = 8766;
bool g_paired = false;
std::thread g_thread;

void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// A paired screen: the server's address from its advert, when the advert names this screen's pin.
bool refresh_paired_address(uint32_t ignore_until) {
  if (static_cast<int32_t>(millis() - ignore_until) < 0) return false;
  HomespeakAdvert a;
  if (!discover_homespeak(&a)) return false;
  if (g_pin.compare(0, a.pin16.size(), a.pin16) != 0) {
    logf("[voice] ignoring a Homespeak advert at %s:%u: its pin %s isn't this screen's", a.host.c_str(), a.port,
         a.pin16.c_str());
    return false;
  }
  if (a.host == g_host && a.port == g_port) return false;
  logf("[voice] Homespeak's advert says %s:%u (was %s:%u); trying it", a.host.c_str(), a.port, g_host.c_str(),
       g_port);
  g_host = a.host;
  g_port = a.port;
  return true;
}

void link_thread() {
  WsClient ws;
  LinkLiveness live;
  LinkRetry retry;
  retry.start_over(millis());
  int mismatches = 0, refusals = 0;
  uint32_t ignore_adverts_until = 0;
  bool last_unreachable = true;  // look for the advert before the first try
  uint32_t last_refusal_log = 0;
  uint32_t seen_rx = 0;
  for (;;) {
    if (g_stop) {
      ws.close();
      g_up = false;
      g_parked = true;
      sleep_ms(200);
      continue;
    }
    if (g_halt) {
      if (ws.up()) ws.close();
      g_up = false;
      sleep_ms(1000);
      continue;
    }
    if (!ws.up()) {
      if (!retry.due(millis())) {
        sleep_ms(100);
        continue;
      }
      if (kHasPairing && g_paired && last_unreachable) refresh_paired_address(ignore_adverts_until);
      // From the address in use, not from whether this try changed it: a link that came up at an advert's address
      // and dropped is still at it, and a failure there goes back to the stored address like any other.
      const bool from_advert = kHasPairing && g_paired && (g_host != g_stored_host || g_port != g_stored_port);
      std::string addr;
      if (!resolve_host(g_host, &addr)) {
        logf("[voice] %s doesn't resolve", g_host.c_str());
        retry.attempted(millis(), random32());
        continue;
      }
      {
        std::lock_guard<std::mutex> lock(g_mu);
        g_addr = addr;
      }
      int status = 0;
      TlsConn::Result res = TlsConn::Result::Ok;
      std::string err;
      if (ws.open(addr, g_port, g_pin, g_path, g_auth + "\r\n", 15000, &status, &res, &err)) {
        logf("[voice] connected to %s:%u (wss, pinned)", addr.c_str(), g_port);
        live.connected(millis());
        retry.connected(millis());
        mismatches = refusals = 0;
        g_token_refused = false;
        g_pin_mismatch = false;
        last_unreachable = false;
        seen_rx = ws.rx_count();
        // Protocol 1.0: the screen's hello comes first (Homespeak docs/protocol.md, "Versions").
        ws.send_text(voice_hello(g_fw, g_screen_p2, kBoardName));
        g_up = true;
        continue;
      }
      if (res == TlsConn::Result::PinMismatch) {
        logf("[voice] TLS: the certificate at %s:%u (sha256 %s) doesn't match the pin; not connecting",
             g_host.c_str(), g_port, ws.peer_sha256().c_str());
        if (from_advert) {
          // Anyone can copy an advert: back to the stored address at once, and no adverts for 10 minutes.
          g_host = g_stored_host;
          g_port = g_stored_port;
          ignore_adverts_until = millis() + 600000;
          continue;
        }
        if (!g_paired || ++mismatches >= kMismatchesToReport) g_pin_mismatch = true;
        retry.attempted(millis(), random32(), true);
        continue;
      }
      last_unreachable = status == 0;
      if (status == 401) {
        logf("[voice] Homespeak refused this screen's token (HTTP 401, %d in a row)", refusals + 1);
        if (++refusals >= kRefusalsToReport) g_token_refused = true;
      } else if (last_refusal_log == 0 || millis() - last_refusal_log >= 60000) {
        logf("[voice] link to %s:%u failed: %s", g_host.c_str(), g_port, err.c_str());
        last_refusal_log = millis() | 1;
      }
      if (from_advert && status == 0) {
        // An advert's address that doesn't answer is no reason to wait: back to the stored address at once, and no
        // adverts for 10 minutes (as for a mismatch, and as the boards do), so a copied advert can't hold the link.
        g_host = g_stored_host;
        g_port = g_stored_port;
        ignore_adverts_until = millis() + 600000;
        last_unreachable = false;
        continue;
      }
      retry.attempted(millis(), random32(), g_token_refused || status == 429);
      continue;
    }
    // Up.
    std::deque<std::string> out, bout;
    {
      std::lock_guard<std::mutex> lock(g_mu);
      out.swap(g_out);
      bout.swap(g_bin_out);
    }
    for (auto& m : out) ws.send_text(m);
    for (auto& m : bout) ws.send_binary(m);
    std::vector<WsClient::Message> in;
    const bool alive = ws.up() && ws.poll(20, &in);
    if (ws.rx_count() != seen_rx) {
      seen_rx = ws.rx_count();
      live.heard(millis());
    }
    if (!in.empty()) {
      std::lock_guard<std::mutex> lock(g_mu);
      for (auto& m : in) {
        if (m.binary) {
          if (!g_screen_p2) continue;
          if (g_bin_in.size() >= kMaxBinIn) g_bin_in.pop_front();  // p2 sees the gap in seq and resyncs
          g_bin_in.push_back(std::move(m.data));
        } else if (m.data.find("\"t\":\"ping\"") != std::string::npos) {
          g_out.push_back("{\"t\":\"pong\"}");  // answered here, so a busy UI loop can't make the link look dead
        } else {
          if (g_in.size() >= kMaxInbound) {
            auto it = g_in.begin();
            while (it != g_in.end() && it->find("\"t\":\"level\"") == std::string::npos) ++it;
            g_in.erase(it != g_in.end() ? it : g_in.begin());
          }
          g_in.push_back(std::move(m.data));
        }
      }
    }
    if (!alive) {
      logf("[voice] disconnected");
      g_up = false;
      retry.disconnected(millis(), random32(), false);
      last_unreachable = true;
      std::lock_guard<std::mutex> lock(g_mu);
      g_out.clear();
      g_bin_out.clear();
      continue;
    }
    const uint32_t now = millis();
    if (live.dead(now)) {
      logf("[voice] nothing from the server for %u s: closing the link", static_cast<unsigned>(live.quiet_ms(now) / 1000));
      ws.close();
      g_up = false;
      retry.disconnected(now, random32(), false);
      live.connected(now);
      last_unreachable = true;
    } else if (live.ping_due(now)) {
      ws.send_ping();
    }
  }
}

}  // namespace

void voice_begin(const PanelConfig& cfg, const char* fw, bool screen_p2) {
  const auto link = voice_link_settings(cfg);
  if (!link) return;
  const auto url = parse_voice_url(link->url);
  if (!url || !url->tls || link->pin.size() != 64) {
    logf("[voice] the server must be wss:// with a 64-hex pin; voice off");
    return;
  }
  g_host = g_stored_host = url->host;
  g_port = g_stored_port = url->port;
  g_pin = link->pin;
  g_paired = link->paired;
  g_path = "/v1/screen?name=" + device_id();
  g_auth = "Authorization: Bearer " + link->token;
  g_fw = fw;
  g_screen_p2 = screen_p2;
  g_enabled = true;
  logf("[voice] server wss://%s:%u as %s%s, certificate pin sha256 %s", g_host.c_str(), g_port, device_id().c_str(),
       g_paired ? ", paired" : "", g_pin.c_str());
  g_thread = std::thread(link_thread);
  g_thread.detach();
}

bool voice_enabled() { return g_enabled; }

void voice_stop_for_restart(uint32_t timeout_ms) {
  if (!g_enabled) return;
  g_stop = true;
  const uint32_t start = millis();
  while (!g_parked && millis() - start < timeout_ms) sleep_ms(20);
}

bool voice_link_up() { return g_up.load(); }

bool voice_fetch_target(VoiceFetchTarget* out) {
  if (!g_enabled || !g_up) return false;
  std::lock_guard<std::mutex> lock(g_mu);
  out->addr = g_addr;
  out->port = g_port;
  out->ca_pem = g_pin;  // on Linux: the pin itself (64 hex), checked in the download's TLS handshake
  out->auth = g_auth;
  return true;
}

bool voice_halted() { return g_halt.load(); }
bool voice_pin_mismatch() { return g_pin_mismatch.load(); }
bool voice_token_refused() { return g_token_refused.load(); }

std::string voice_status() {
  if (!g_enabled) return "link off";
  std::string s = "link wss://" + g_host + ":" + std::to_string(g_port) + (g_up ? " up" : " down");
  if (g_pin_mismatch) s += ", certificate doesn't match the pin";
  else if (g_token_refused) s += ", token refused (HTTP 401)";
  else if (g_halt) s += ", stopped (protocol)";
  return s;
}

void voice_halt(const char* why) {
  if (g_halt.exchange(true)) return;
  logf("[voice] stopping the link: %s", why);
}

void voice_loop(void (*on_message)(std::string_view), void (*on_link)(bool up)) {
  if (!g_enabled) return;
  const bool up = g_up.load();
  if (up != g_seen_up) {
    g_seen_up = up;
    if (on_link) on_link(up);
  }
  std::deque<std::string> in;
  {
    std::lock_guard<std::mutex> lock(g_mu);
    in.swap(g_in);
  }
  if (on_message == nullptr) return;
  for (const auto& m : in) on_message(m);
}

void voice_send(const std::string& msg) {
  if (!g_up) return;
  std::lock_guard<std::mutex> lock(g_mu);
  if (g_out.size() >= kMaxOutbound) g_out.pop_front();
  g_out.push_back(msg);
}

void voice_poll_binary(void (*on_binary)(const uint8_t* p, size_t n)) {
  if (!g_enabled || !g_screen_p2) return;
  std::deque<std::string> in;
  {
    std::lock_guard<std::mutex> lock(g_mu);
    in.swap(g_bin_in);
  }
  if (on_binary == nullptr) return;
  for (const auto& m : in) on_binary(reinterpret_cast<const uint8_t*>(m.data()), m.size());
}

void voice_send_binary(const std::string& msg) {
  if (!g_up || !g_screen_p2) return;
  std::lock_guard<std::mutex> lock(g_mu);
  if (g_bin_out.size() >= kMaxBinOut) g_bin_out.pop_front();
  g_bin_out.push_back(msg);
}
