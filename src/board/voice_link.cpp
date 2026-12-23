// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/voice_link.h"

#include <Arduino.h>
#include <NetworkClientSecure.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <freertos/idf_additions.h>

#include <atomic>
#include <deque>
#include <mutex>

#include "board/device_id.h"
#include "board/discovery.h"
#include "board/resolve.h"
#include "core/link_liveness.h"
#include "core/link_retry.h"
#include "core/pairing.h"
#include "core/voice_state.h"

namespace {

constexpr size_t kMaxInbound = 32;
constexpr size_t kMaxOutbound = 8;
// Screen protocol 2 (core/p2.h) in binary frames. Received frames are copied into PSRAM and handed over through a
// fixed ring, so they take no internal RAM. A full ring drops the oldest: the session notices the gap in seq and
// asks for the state again.
constexpr size_t kMaxBinIn = 16;
constexpr size_t kMaxBinOut = 8;
constexpr size_t kMaxBinBytes = 16 * 1024;  // a doorbell chunk (8 KB) and its head, with room
struct BinMsg {
  uint8_t* p = nullptr;
  size_t n = 0;
};

WebSocketsClient g_ws;
std::mutex g_mu;
std::deque<std::string> g_in;
std::deque<std::string> g_out;
BinMsg* g_bin_in = nullptr;  // kMaxBinIn entries, in PSRAM: allocated by voice_begin when protocol 2 is on
size_t g_bin_head = 0, g_bin_count = 0;  // under g_mu
std::deque<std::string> g_bin_out;        // under g_mu
bool g_screen_p2 = false;
std::atomic<bool> g_up{false};
bool g_enabled = false;
bool g_seen_up = false;
std::atomic<bool> g_halt{false};  // the server speaks another protocol major: stop until updated
std::atomic<bool> g_stop{false};    // a restart is coming: close the link and park (voice_stop_for_restart)
std::atomic<bool> g_parked{false};
std::string g_path, g_auth, g_host, g_fw;
std::string g_addr;  // g_host resolved (board/resolve.h): the clients are given the address, never the name
uint16_t g_port = 8766;
bool g_tls = true;
std::string g_pin;  // 64 lowercase hex digits, for wss://
// The server's certificate, learnt from a handshake and kept only if its SHA-256 is the pin; then the
// WebSocket's only trust anchor (WiFiClientSecure keeps the pointer, so it lives as long as the task).
std::string g_ca_pem;
TaskHandle_t g_task = nullptr;
LinkLiveness g_live;  // voice task only (on_event runs inside g_ws.loop())
LinkRetry g_retry;    // voice task only: when to try the link again (core/link_retry.h)
// Between tries the library's own reconnect timer is set out of reach, so only g_retry starts an attempt.
constexpr unsigned long kLibraryNeverMs = 0x7FFFFFFFUL;
std::atomic<bool> g_pin_mismatch{false};
bool g_paired = false;  // the server this screen paired with: its address may be refreshed from its advert
std::string g_stored_host;  // the paired (or typed) address, which an advert never replaces for good
uint16_t g_stored_port = 0;
uint32_t g_ignore_adverts_until = 0;
int g_mismatches = 0;  // in a row, at the stored address
constexpr int kMismatchesToReport = 3;
// HTTP 401 on the handshake, in a row: one odd answer (a server starting up) doesn't stop the panel.
std::atomic<bool> g_token_refused{false};
int g_refusals = 0;
constexpr int kRefusalsToReport = 3;

void log_memory(const char* when) {
  Serial.printf("[voice] %s: heap internal %u free (min %u, largest %u), PSRAM %u free\n", when,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

// Connect once without checking, take the certificate the server presents, and keep it (as PEM) only if
// its SHA-256 is the pin. Nothing is sent on this connection. The WebSocket then accepts only that
// certificate (mbedTLS with it as the only CA), so the bearer token goes only to the pinned server.
// A wrong certificate at an address an advert gave (not the stored one) says nothing about Homespeak: anyone can
// copy its advert. Only the stored address counts, and for a paired screen only after kMismatchesToReport in a row,
// so one odd answer doesn't stop the panel.
bool g_learn_mismatch = false;  // the last learn_pinned_certificate() failed on a wrong pin, not on reaching it

bool learn_pinned_certificate(bool from_advert) {
  std::string got, pem;
  g_learn_mismatch = false;
  if (!fetch_server_certificate(g_addr, g_port, &got, &pem)) {
    Serial.printf("[voice] TLS: can't reach %s:%u (or it sent no certificate)\n", g_host.c_str(), g_port);
    return false;
  }
  if (got != g_pin) {
    g_learn_mismatch = true;
    Serial.printf("[voice] TLS: the certificate at %s:%u (sha256 %s) doesn't match the pin; not connecting\n",
                  g_host.c_str(), g_port, got.c_str());
    if (!from_advert && (!g_paired || ++g_mismatches >= kMismatchesToReport)) g_pin_mismatch = true;
    return false;
  }
  g_ca_pem = pem;
  g_mismatches = 0;
  g_pin_mismatch = false;
  Serial.printf("[voice] TLS: certificate pin sha256 %s matches\n", got.c_str());
  return true;
}

// A paired screen: find the server's current address from its advert, if the advert names the pinned certificate.
// The pin still decides: an advert with another pin is ignored, and the stored address is kept. True when the
// address to try now came from the advert (it is checked like any other, and on a mismatch the stored one is tried).
bool refresh_paired_address() {
  if (static_cast<int32_t>(millis() - g_ignore_adverts_until) < 0) return false;
  HomespeakAdvert a;
  if (!discover_homespeak(&a)) return false;
  if (g_pin.compare(0, a.pin16.size(), a.pin16) != 0) {
    Serial.printf("[voice] ignoring a Homespeak advert at %s:%u: its pin %s isn't this screen's\n", a.host.c_str(),
                  a.port, a.pin16.c_str());
    return false;
  }
  if (a.host == g_stored_host && a.port == g_stored_port) return false;
  Serial.printf("[voice] Homespeak's advert says %s:%u (stored %s:%u); trying it\n", a.host.c_str(), a.port,
                g_stored_host.c_str(), g_stored_port);
  g_host = a.host;
  g_port = a.port;
  return true;
}

void on_event(WStype_t type, uint8_t* payload, size_t len) {
  if (type != WStype_DISCONNECTED && type != WStype_ERROR) g_live.heard(millis());  // a pong, a ping, a message
  switch (type) {
    case WStype_CONNECTED: {
      Serial.printf("[voice] connected (%s)\n", g_tls ? "wss, pinned" : "plain ws");
      g_live.connected(millis());
      g_retry.connected(millis());
      g_up = true;
      g_refusals = 0;
      g_token_refused = false;
      // Protocol 1.0: the screen's hello comes first (nightstand-voice docs/protocol.md, "Versions").
      const std::string hello = voice_hello(g_fw, g_screen_p2);
      g_ws.sendTXT(hello.c_str(), hello.size());
      static bool logged = false;
      if (!logged) {
        logged = true;
        log_memory("link up");
        Serial.printf("[voice] task stack: %u bytes never used\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
      }
      break;
    }
    case WStype_DISCONNECTED:
      if (g_up) Serial.println("[voice] disconnected");
      if (payload != nullptr &&
          disconnect_is_unauthorized(std::string_view(reinterpret_cast<const char*>(payload), len))) {
        Serial.printf("[voice] Homespeak refused this screen's token (HTTP 401, %d in a row)\n", g_refusals + 1);
        // It won't change by itself: from then on the retries wait at least kLinkRefusedMs (g_retry).
        if (++g_refusals >= kRefusalsToReport) g_token_refused = true;
      } else if (payload != nullptr && len > 0) {
        // Any other refusal of the upgrade (e.g. HTTP 404: Homespeak knows the token but not this screen) was silent:
        // the first 7B retried every 6 s for hours with nothing in its log (2026-12-19). Log it, at most once a minute.
        static bool logged_once = false;
        static uint32_t last_ms = 0;
        const uint32_t now = millis();
        if (!logged_once || now - last_ms >= 60000) {
          Serial.printf("[voice] link refused or failed: %.*s\n", static_cast<int>(len),
                        reinterpret_cast<const char*>(payload));
          logged_once = true;
          last_ms = now;
        }
      }
      // The next try waits, counted from now. A link that was up backs off (or starts over if it was stable); an
      // attempt that failed before it came up (an HTTP upgrade refused, or one that hung to the library's header
      // timeout) gets a full wait from its failure, not whatever was left from when it started.
      if (g_up) {
        g_retry.disconnected(millis(), esp_random(), g_token_refused);
      } else {
        g_retry.attempted(millis(), esp_random(), g_token_refused);
      }
      g_up = false;
      {
        std::lock_guard<std::mutex> lock(g_mu);
        g_out.clear();
        g_bin_out.clear();
      }
      break;
    case WStype_BIN: {
      if (g_bin_in == nullptr || len == 0 || len > kMaxBinBytes) break;
      auto* copy = static_cast<uint8_t*>(heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (copy == nullptr) break;
      memcpy(copy, payload, len);
      std::lock_guard<std::mutex> lock(g_mu);
      if (g_bin_count == kMaxBinIn) {
        heap_caps_free(g_bin_in[g_bin_head].p);
        g_bin_head = (g_bin_head + 1) % kMaxBinIn;
        --g_bin_count;
      }
      g_bin_in[(g_bin_head + g_bin_count) % kMaxBinIn] = BinMsg{copy, len};
      ++g_bin_count;
      break;
    }
    case WStype_TEXT: {
      std::string_view m(reinterpret_cast<const char*>(payload), len);
      // Answer the server's keepalive here, so a busy UI loop can't make the link look dead.
      if (m.find("\"t\":\"ping\"") != std::string_view::npos) {
        g_ws.sendTXT("{\"t\":\"pong\"}");
        break;
      }
      std::lock_guard<std::mutex> lock(g_mu);
      if (g_in.size() >= kMaxInbound) {
        // Full (the UI loop is behind): shed the oldest level reading, which nobody misses, so a
        // state or the final reply is never lost; only if there is none, the oldest message.
        auto it = g_in.begin();
        while (it != g_in.end() && it->find("\"t\":\"level\"") == std::string::npos) ++it;
        g_in.erase(it != g_in.end() ? it : g_in.begin());
      }
      g_in.emplace_back(m);
      break;
    }
    default:
      break;
  }
}

void voice_task(void*) {
  bool started = false;
  bool wifi_was_down = false;
  g_retry.start_over(millis());
  for (;;) {
    if (g_stop) {
      if (started) {
        g_ws.disconnect();  // close TLS here, while Wi-Fi is still up, not while esp_restart() resets this core
        started = false;
      }
      g_up = false;
      g_parked = true;
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    if (g_halt) {
      if (started) {
        g_ws.disconnect();
        started = false;
        g_up = false;
      }
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    if (WiFi.status() != WL_CONNECTED) {
      if (g_up) {
        g_up = false;
        g_ws.disconnect();
      }
      wifi_was_down = true;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (wifi_was_down) {
      wifi_was_down = false;
      g_retry.start_over(millis());  // a new Wi-Fi link: try Homespeak at once, then back off from the start
    }
    if (!started) {
      // Before the WebSocket exists (resolving, learning the certificate): the same backoff, in short sleeps so a
      // restart or a halt is still seen at once.
      if (!g_retry.due(millis())) {
        vTaskDelay(pdMS_TO_TICKS(100));
        continue;
      }
      bool from_advert = false;
      if (kHasPairing && g_paired && g_tls && g_ca_pem.empty()) from_advert = refresh_paired_address();
      // A name is resolved here, once per start: the WebSocket client (and the TLS probe) given a name would look
      // it up through Network.hostByName(), which can run lwIP without its core lock (board/resolve.h). With
      // wss:// the certificate is then checked against the address, as with an address in the URL.
      if (!resolve_host(g_host, &g_addr)) {
        Serial.printf("[voice] %s doesn't resolve\n", g_host.c_str());
        g_retry.attempted(millis(), esp_random());
        continue;
      }
      if (g_tls) {
        if (g_ca_pem.empty()) {
          log_memory("before TLS");
          if (!learn_pinned_certificate(from_advert)) {
            if (from_advert) {
              // Back to the stored address straight away, and no adverts for 10 minutes.
              g_host = g_stored_host;
              g_port = g_stored_port;
              g_ignore_adverts_until = millis() + 600000;
              continue;
            }
            // A wrong pin won't fix itself: at least kLinkRefusedMs. Unreachable: back off, with jitter.
            g_retry.attempted(millis(), esp_random(), g_learn_mismatch);
            continue;
          }
        }
        g_ws.beginSslWithCA(g_addr.c_str(), g_port, g_path.c_str(), g_ca_pem.c_str());
      } else {
        g_ws.begin(g_addr.c_str(), g_port, g_path.c_str());
      }
      g_ws.setExtraHeaders(g_auth.c_str());
      g_ws.onEvent(on_event);
      g_ws.setReconnectInterval(kLibraryNeverMs);  // only g_retry starts an attempt (below)
      // No enableHeartbeat: it closed a slow link whose pong came late behind a doorbell frame. g_live below
      // pings and calls the link dead only when nothing has come from the server for 45 s (core/link_liveness.h).
      started = true;
      g_retry.start_over(millis());  // the server answered (or there's no TLS to learn): the first try now
    }
    if (g_retry.due(millis())) {
      // Down and due: let the library make one connect attempt in this loop(), then put its timer out of reach.
      // A connect in progress (the HTTP upgrade) isn't restarted by this; it only makes the next wait longer.
      g_ws.setReconnectInterval(0);
      g_ws.loop();  // a TCP connect (and TLS) runs inside this call, for up to seconds
      g_ws.setReconnectInterval(kLibraryNeverMs);
      // The wait counts from when the attempt returned: a connect that timed out must not make the next one due at
      // once (screens timing out together would retry in step).
      g_retry.attempted(millis(), esp_random(), g_token_refused);
    } else {
      g_ws.loop();
    }
    if (g_up) {
      const uint32_t now = millis();
      if (g_live.dead(now)) {
        Serial.printf("[voice] nothing from the server for %lu s: closing the link\n",
                      static_cast<unsigned long>(g_live.quiet_ms(now) / 1000));
        g_ws.disconnect();  // WStype_DISCONNECTED clears g_up and schedules the next try (g_retry)
        g_live.connected(now);  // and doesn't close again before then
      } else if (g_live.ping_due(now)) {
        g_ws.sendPing();
      }
      std::deque<std::string> out;
      {
        std::lock_guard<std::mutex> lock(g_mu);
        out.swap(g_out);
      }
      for (auto& m : out) g_ws.sendTXT(m.c_str(), m.size());
      std::deque<std::string> bin;
      {
        std::lock_guard<std::mutex> lock(g_mu);
        bin.swap(g_bin_out);
      }
      for (auto& m : bin) g_ws.sendBIN(reinterpret_cast<const uint8_t*>(m.data()), m.size());
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

}  // namespace

void voice_begin(const PanelConfig& cfg, const char* fw, bool screen_p2) {
  const auto link = voice_link_settings(cfg);
  if (!link) {
    if (!cfg.voice_url.empty() && !cfg.voice_token.empty()) Serial.println("[voice] bad voice server settings; voice off");
    return;
  }
  const auto url = parse_voice_url(link->url);
  if (!url) return;
  g_host = url->host;
  g_port = url->port;
  g_stored_host = g_host;
  g_stored_port = g_port;
  g_tls = url->tls;
  g_pin = link->pin;
  g_paired = link->paired;
  g_path = "/v1/screen?name=" + device_id();
  g_auth = "Authorization: Bearer " + link->token;
  g_fw = fw;
  if (screen_p2) {
    g_bin_in = static_cast<BinMsg*>(heap_caps_calloc(kMaxBinIn, sizeof(BinMsg), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    g_screen_p2 = g_bin_in != nullptr;
  }
  g_enabled = true;
  Serial.printf("[voice] server %s://%s:%u as %s%s%s\n", g_tls ? "wss" : "ws", g_host.c_str(), g_port,
                device_id().c_str(), g_tls ? (g_paired ? ", paired, certificate pin sha256 " : ", certificate pin sha256 ")
                                            : " (plain, not encrypted)",
                g_tls ? g_pin.c_str() : "");
  // The TLS handshake (P-384 ECDSA) needs more stack than plain ws:// (6 KB): voice_dev used 3.8 KB, so 8 KB.
  // The stack is in PSRAM: internal RAM is what Wi-Fi and lwIP run out of on wss:// (this task never writes
  // flash, so it never runs with the cache off). mbedTLS's buffers are in PSRAM too
  // (CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC).
  if (xTaskCreatePinnedToCoreWithCaps(voice_task, "voice", g_tls ? 8192 : 6144, nullptr, 1, &g_task, 0,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    Serial.println("[voice] no memory for the voice task; voice off");
    g_enabled = false;
  }
}

bool voice_enabled() { return g_enabled; }

void voice_stop_for_restart(uint32_t timeout_ms) {
  if (!g_enabled || g_task == nullptr) return;
  g_stop = true;
  const uint32_t start = millis();
  while (!g_parked && millis() - start < timeout_ms) delay(20);
  Serial.printf("[voice] link closed for restart%s\n", g_parked ? "" : " (timed out)");
}

bool voice_link_up() { return g_up.load(); }

bool voice_fetch_target(VoiceFetchTarget* out) {
  // g_addr, g_port and g_ca_pem are set by the voice task before it connects and stay as they are while the link
  // is up.
  if (!g_enabled || !g_tls || !g_up || g_ca_pem.empty()) return false;
  out->addr = g_addr;
  out->port = g_port;
  out->ca_pem = g_ca_pem;
  out->auth = g_auth;
  return true;
}

bool voice_halted() { return g_halt.load(); }
bool voice_pin_mismatch() { return g_pin_mismatch.load(); }
bool voice_token_refused() { return g_token_refused.load(); }

std::string voice_status() {
  if (!g_enabled) return "voice off";
  char buf[200];
  snprintf(buf, sizeof(buf), "voice %s://%s:%u %s%s%s; voice task stack %u bytes never used", g_tls ? "wss" : "ws",
           g_host.c_str(), g_port, g_up ? "up" : "down", g_tls ? (g_ca_pem.empty() ? ", pin not yet checked" : ", pinned") : ", plain",
           g_pin_mismatch ? ", certificate doesn't match the pin"
                          : (g_token_refused ? ", token refused (HTTP 401)" : (g_halt ? ", stopped (protocol)" : "")),
           g_task ? (unsigned)uxTaskGetStackHighWaterMark(g_task) : 0u);
  return buf;
}

void voice_halt(const char* why) {
  if (g_halt.exchange(true)) return;
  Serial.printf("[voice] stopping the link: %s\n", why);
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
  if (!g_enabled || g_bin_in == nullptr) return;
  for (;;) {
    BinMsg m;
    {
      std::lock_guard<std::mutex> lock(g_mu);
      if (g_bin_count == 0) return;
      m = g_bin_in[g_bin_head];
      g_bin_in[g_bin_head] = BinMsg{};
      g_bin_head = (g_bin_head + 1) % kMaxBinIn;
      --g_bin_count;
    }
    if (on_binary != nullptr) on_binary(m.p, m.n);
    heap_caps_free(m.p);
  }
}

void voice_send_binary(const std::string& msg) {
  if (!g_up || !g_screen_p2) return;
  std::lock_guard<std::mutex> lock(g_mu);
  if (g_bin_out.size() >= kMaxBinOut) g_bin_out.pop_front();
  g_bin_out.push_back(msg);
}
