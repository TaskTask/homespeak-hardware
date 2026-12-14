#include "board/voice_link.h"

#include <Arduino.h>
#include <WebSocketsClient.h>
#include <WiFi.h>

#include <atomic>
#include <deque>
#include <mutex>

#include "core/voice_state.h"

namespace {

constexpr size_t kMaxInbound = 32;
constexpr size_t kMaxOutbound = 8;

WebSocketsClient g_ws;
std::mutex g_mu;
std::deque<std::string> g_in;
std::deque<std::string> g_out;
std::atomic<bool> g_up{false};
bool g_enabled = false;
bool g_seen_up = false;
std::string g_path, g_auth, g_host;
uint16_t g_port = 8765;

void on_event(WStype_t type, uint8_t* payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED:
      Serial.println("[voice] connected");
      g_up = true;
      break;
    case WStype_DISCONNECTED:
      if (g_up) Serial.println("[voice] disconnected");
      g_up = false;
      {
        std::lock_guard<std::mutex> lock(g_mu);
        g_out.clear();
      }
      break;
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
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      if (g_up) {
        g_up = false;
        g_ws.disconnect();
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!started) {
      g_ws.begin(g_host.c_str(), g_port, g_path.c_str());
      g_ws.setExtraHeaders(g_auth.c_str());
      g_ws.onEvent(on_event);
      g_ws.setReconnectInterval(5000);
      g_ws.enableHeartbeat(15000, 5000, 2);
      started = true;
    }
    g_ws.loop();
    if (g_up) {
      std::deque<std::string> out;
      {
        std::lock_guard<std::mutex> lock(g_mu);
        out.swap(g_out);
      }
      for (auto& m : out) g_ws.sendTXT(m.c_str(), m.size());
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

}  // namespace

void voice_begin(const PanelConfig& cfg) {
  const auto url = parse_voice_url(cfg.voice_url);
  if (!url || cfg.voice_token.empty()) {
    if (!cfg.voice_url.empty()) Serial.println("[voice] bad voice server URL; voice off");
    return;
  }
  g_host = url->host;
  g_port = url->port;
  g_path = "/v1/screen?name=" + cfg.panel;
  g_auth = "Authorization: Bearer " + cfg.voice_token;
  g_enabled = true;
  Serial.printf("[voice] server ws://%s:%u as %s\n", g_host.c_str(), g_port, cfg.panel.c_str());
  xTaskCreatePinnedToCore(voice_task, "voice", 6144, nullptr, 1, nullptr, 0);
}

bool voice_enabled() { return g_enabled; }

bool voice_link_up() { return g_up.load(); }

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
