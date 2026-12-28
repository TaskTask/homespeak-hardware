// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/net.h"

#include <Arduino.h>
#if !defined(NS_P2_ONLY)
#include <PubSubClient.h>
#endif
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <esp_random.h>

#include <atomic>
#include <deque>
#include <mutex>

#include "board/device_id.h"
#include "board/ota.h"
#include "board/resolve.h"
#include "board/voice_link.h"
#include "core/backlight_report.h"
#include "core/backoff.h"
#include "core/doorbell.h"
#include "core/lux_report.h"
#include "core/net_health.h"
#include "core/net_watchdog.h"
#include "core/wifi_join.h"
#include "core/mqtt_framer.h"
#include "core/protocol.h"
#include "core/screen.h"

#ifndef NS_FIRMWARE_VERSION
#define NS_FIRMWARE_VERSION "dev"
#endif

namespace {

// entityUpd lines are long, and a doorbell camera frame is up to kMaxFrameBytes (core/doorbell.h). PubSubClient
// takes a 16-bit size; the buffer is allocated from PSRAM.
constexpr uint16_t kMqttBuffer = 65535;
constexpr uint32_t kMinBackoffMs = 2000;
constexpr uint32_t kMaxBackoffMs = 60000;
constexpr size_t kMaxInbound = 64;
constexpr size_t kMaxOutbound = 16;

PanelConfig g_cfg;
void (*g_on_payload)(std::string_view) = nullptr;
#if !defined(NS_P2_ONLY)
// The broker connection, with every byte read passed through a MqttFramer (core/mqtt_framer.h).
class FramedClient : public Client {
 public:
  explicit FramedClient(WiFiClient& c) : c_(c) {}
  bool mid_packet() const { return framer_.mid_packet(); }
  int connect(IPAddress ip, uint16_t port) override {
    framer_.reset();
    return c_.connect(ip, port);
  }
  int connect(const char* host, uint16_t port) override {
    framer_.reset();
    return c_.connect(host, port);
  }
  size_t write(uint8_t b) override { return c_.write(b); }
  size_t write(const uint8_t* buf, size_t size) override { return c_.write(buf, size); }
  int available() override { return c_.available(); }
  int read() override {
    const int b = c_.read();
    if (b >= 0) framer_.feed(static_cast<uint8_t>(b));
    return b;
  }
  int read(uint8_t* buf, size_t size) override {
    const int n = c_.read(buf, size);
    for (int i = 0; i < n; ++i) framer_.feed(buf[i]);
    return n;
  }
  int peek() override { return c_.peek(); }
  void flush() override { c_.flush(); }
  void stop() override {
    c_.stop();
    framer_.reset();
  }
  uint8_t connected() override { return c_.connected(); }
  operator bool() override { return static_cast<bool>(c_); }

 private:
  WiFiClient& c_;
  MqttFramer framer_;
};

WiFiClient g_tcp;
FramedClient g_link(g_tcp);
PubSubClient g_mqtt(g_link);
#endif
std::string g_send_topic, g_recv_topic, g_lwt_topic, g_lux_topic, g_backlight_topic, g_image_topic, g_client_id;
std::string g_boot_topic;
std::string g_boot_report;  // retained on tele/<panel>/boot (board/ota.cpp); g_mu
bool g_boot_new = false;    // g_mu: (re)publish it

std::mutex g_mu;
std::deque<std::string> g_in;   // net task -> main
std::deque<std::string> g_out;  // main -> net task (already wrapped)
std::string g_frame;            // the newest doorbell camera frame not yet taken (an older one is dropped)
bool g_frame_new = false;
bool g_lux_present = false;
float g_lux = -1.f;
bool g_lux_new = false;

std::atomic<int> g_backlight_duty{-1};  // -1 until main reports the applied duty
std::atomic<bool> g_mqtt_up{false};
std::atomic<bool> g_wifi_up{false};
std::atomic<int> g_rssi{0};  // dBm, read on this task once a second (0 off Wi-Fi), so the UI loop never asks the driver
std::atomic<uint32_t> g_session{0};
char g_ip[16] = "";

#if !defined(NS_P2_ONLY)
void on_message(char* topic, uint8_t* payload, unsigned int len) {
  if (g_image_topic == topic) {
    if (len > kMaxFrameBytes) return;
    std::lock_guard<std::mutex> lock(g_mu);
    g_frame.assign(reinterpret_cast<const char*>(payload), len);
    g_frame_new = true;
    return;
  }
  if (g_send_topic != topic) return;
  std::lock_guard<std::mutex> lock(g_mu);
  if (g_in.size() >= kMaxInbound) g_in.pop_front();
  g_in.emplace_back(reinterpret_cast<const char*>(payload), len);
}

#endif

void drop_outbound() {
  std::lock_guard<std::mutex> lock(g_mu);
  g_out.clear();  // taps from before an outage must not fire after it
}

#if !defined(NS_P2_ONLY)
std::string device_block() {
  return "\"availability_topic\":\"" + g_lwt_topic +
         "\",\"payload_available\":\"Online\",\"payload_not_available\":\"Offline\","
         "\"device\":{\"identifiers\":[\"" + g_cfg.panel + "\"],\"name\":\"" + g_cfg.panel +
         "\",\"model\":\"nightstand-screen " + std::string(kBoardName) + "\",\"sw_version\":\"" NS_FIRMWARE_VERSION "\"}}";
}

void publish_sensor_discovery(const std::string& id, const char* name, const std::string& state_topic,
                              const char* extra) {
  std::string j = "{\"name\":\"" + std::string(name) + "\",\"unique_id\":\"" + id + "\",\"object_id\":\"" + id +
                  "\",\"state_topic\":\"" + state_topic + "\"," + extra +
                  "\"state_class\":\"measurement\"," + device_block();
  g_mqtt.publish(("homeassistant/sensor/" + id + "/config").c_str(), j.c_str(), true);
}

// A text sensor read out of the boot report; the whole report is its attributes.
void publish_boot_discovery(const char* suffix, const char* name, const char* field, const char* icon) {
  const std::string id = g_cfg.panel + suffix;
  std::string j = "{\"name\":\"" + std::string(name) + "\",\"unique_id\":\"" + id + "\",\"object_id\":\"" + id +
                  "\",\"state_topic\":\"" + g_boot_topic + "\",\"value_template\":\"{{ value_json." + field +
                  " }}\",\"json_attributes_topic\":\"" + g_boot_topic + "\",\"icon\":\"" + icon +
                  "\",\"entity_category\":\"diagnostic\"," + device_block();
  g_mqtt.publish(("homeassistant/sensor/" + id + "/config").c_str(), j.c_str(), true);
}

void publish_discovery() {
  publish_boot_discovery("_firmware", "Firmware", "fw", "mdi:chip");
  publish_boot_discovery("_last_reset", "Last restart", "reset", "mdi:restart-alert");
  publish_boot_discovery("_ota", "Firmware update", "ota", "mdi:update");
  if (g_lux_present) {
    publish_sensor_discovery(g_cfg.panel + "_lux", "Illuminance", g_lux_topic,
                             "\"device_class\":\"illuminance\",\"unit_of_measurement\":\"lx\",");
  }
  publish_sensor_discovery(g_cfg.panel + "_brightness", "Backlight", g_backlight_topic,
                           "\"unit_of_measurement\":\"%\",\"icon\":\"mdi:brightness-percent\",");
}

bool mqtt_connect() {
  const char* user = g_cfg.mqtt_user.empty() ? nullptr : g_cfg.mqtt_user.c_str();
  const char* pass = g_cfg.mqtt_user.empty() ? nullptr : g_cfg.mqtt_pass.c_str();
  // By address, resolved here: PubSubClient given a name would look it up through Network.hostByName(), which
  // can run lwIP without its core lock (board/resolve.h).
  std::string ip;
  if (!resolve_host(g_cfg.mqtt_host, &ip)) {
    Serial.printf("[net] mqtt host %s doesn't resolve\n", g_cfg.mqtt_host.c_str());
    return false;
  }
  IPAddress addr;
  addr.fromString(ip.c_str());
  g_mqtt.setServer(addr, g_cfg.mqtt_port);
  if (!g_mqtt.connect(g_client_id.c_str(), user, pass, g_lwt_topic.c_str(), 0, true, "Offline")) {
    Serial.printf("[net] mqtt connect failed state=%d\n", g_mqtt.state());
    return false;
  }
  g_mqtt.publish(g_lwt_topic.c_str(), "Online", true);
  g_mqtt.subscribe(g_send_topic.c_str());
  g_mqtt.subscribe(g_image_topic.c_str());
  publish_discovery();
  {
    std::lock_guard<std::mutex> lock(g_mu);
    g_boot_new = true;  // every session: the broker may have lost the retained copy
  }
  Serial.println("[net] mqtt connected");
  return true;
}

#endif

void net_task(void*) {
  uint32_t next_wifi_ms = 0, next_mqtt_ms = 0;
  // Jittered (core/backoff.h): after a broker restart the screens don't all come back on the same tick.
  Backoff wifi_backoff(kMinBackoffMs, kMaxBackoffMs);
  [[maybe_unused]] Backoff mqtt_backoff(kMinBackoffMs, kMaxBackoffMs);
  bool wifi_started = false;
#if !defined(NS_P2_ONLY)
  LuxReport lux_report;
  BacklightReport backlight_report;
#endif
  NetWatchdog watchdog;
  uint32_t next_rssi_ms = 0;
  for (;;) {
    const uint32_t now = millis();
    const bool wifi = WiFi.status() == WL_CONNECTED;
    if (!wifi) {
      g_rssi = 0;
      next_rssi_ms = now;  // read at once when it joins, however long it was off
    } else if (static_cast<int32_t>(now - next_rssi_ms) >= 0) {
      g_rssi = WiFi.RSSI();
      next_rssi_ms = now + 1000;
    }
    // Off MQTT, or for a screen without a broker off Wi-Fi or its Homespeak link, for minutes: rejoin Wi-Fi, with a
    // growing wait between rejoins. Never a restart: a server that is down must not reboot the screen
    // (core/net_health.h, core/net_watchdog.h).
    NetHealth health;
    health.wifi = wifi;
    health.has_mqtt = kHasMqtt && !g_cfg.mqtt_host.empty();
    health.mqtt_up = g_mqtt_up.load();
    health.voice_expected = voice_enabled() && !voice_halted() && !voice_token_refused() && !voice_pin_mismatch();
    health.voice_up = voice_link_up();
    const bool online = net_online(health);
    const NetWatchdog::Action act = watchdog.update(online, now, esp_random());
    if (act != NetWatchdog::Action::kNone) {
      Serial.printf("[net] offline %u s (wifi %s, voice link %s, ip %s): rejoining Wi-Fi (rejoin %u); internal heap "
                    "%u free (lowest %u), largest %u\n",
                    static_cast<unsigned>(watchdog.offline_ms(now) / 1000), wifi ? "up" : "down",
                    health.voice_expected ? (health.voice_up ? "up" : "down") : "not used",
                    WiFi.localIP().toString().c_str(),
                    static_cast<unsigned>(watchdog.rejoins()),
                    static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                    static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
                    static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
    }
    // Not during a firmware upload over the LAN: dropping Wi-Fi would cut it off.
    if (act == NetWatchdog::Action::kReconnectWifi && wifi_started && !ota_in_progress()) {
      // WiFi.status() can say connected while nothing gets through (voice_dev, a893733): drop the link and join
      // again, so DHCP and DNS start over.
#if !defined(NS_P2_ONLY)
      g_mqtt.disconnect();
#endif
      WiFi.disconnect();
      WiFi.begin(g_cfg.wifi_ssid.c_str(), g_cfg.wifi_pass.c_str());
      wifi_backoff.reset();
      next_wifi_ms = now + kMaxBackoffMs;  // give the new join time before the reconnect path below kicks in
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    if (wifi != g_wifi_up.load()) {
      g_wifi_up = wifi;
      if (wifi) {
        snprintf(g_ip, sizeof(g_ip), "%s", WiFi.localIP().toString().c_str());
        Serial.printf("[net] wifi up %s rssi %d bssid %s ch %d\n", g_ip, WiFi.RSSI(), WiFi.BSSIDstr().c_str(),
                      static_cast<int>(WiFi.channel()));
        wifi_backoff.reset();
        next_mqtt_ms = now;
      } else {
        Serial.println("[net] wifi down");
      }
    }
    if (!wifi) {
      if (g_mqtt_up) g_mqtt_up = false;
      drop_outbound();
      if (static_cast<int32_t>(now - next_wifi_ms) >= 0) {
        if (!wifi_started) {
          WiFi.mode(WIFI_STA);
          // No modem sleep: waking the radio re-initialises the PHY, which allocates from internal RAM
          // (phy_track_pll_init -> esp_timer_create); with internal RAM low that aborted with ESP_ERR_NO_MEM
          // (voice_dev, a893733, 2026-12-15). The screens are mains powered.
          if (!WiFi.setSleep(kWifiJoin.modem_sleep)) Serial.println("[net] couldn't turn Wi-Fi modem sleep off");
          // Every channel scanned, the strongest AP joined (core/wifi_join.h). Applies to every later begin() and
          // reconnect() too; the watchdog's rejoin below goes through the same scan.
          WiFi.setScanMethod(kWifiJoin.scan == WifiScan::kAllChannels ? WIFI_ALL_CHANNEL_SCAN : WIFI_FAST_SCAN);
          WiFi.setSortMethod(kWifiJoin.sort == WifiSort::kBySignal ? WIFI_CONNECT_AP_BY_SIGNAL
                                                                  : WIFI_CONNECT_AP_BY_SECURITY);
          WiFi.setAutoReconnect(true);
          WiFi.begin(g_cfg.wifi_ssid.c_str(), g_cfg.wifi_pass.c_str());
          wifi_started = true;
        } else {
          WiFi.reconnect();
        }
        next_wifi_ms = now + wifi_backoff.next(esp_random());
      }
    } else if (!kHasMqtt || g_cfg.mqtt_host.empty()) {
      // No MQTT: a paired screen (its link is board/voice_link), one still pairing, or an NS_P2_ONLY build.
    }
#if !defined(NS_P2_ONLY)
    else if (!g_mqtt.connected()) {
      if (g_mqtt_up) {
        g_mqtt_up = false;
        Serial.println("[net] mqtt down");
      }
      drop_outbound();
      if (static_cast<int32_t>(now - next_mqtt_ms) >= 0) {
        if (mqtt_connect()) {
          backlight_report.reset();
          mqtt_backoff.reset();
          g_session.fetch_add(1);
          g_mqtt_up = true;
        } else {
          next_mqtt_ms = millis() + mqtt_backoff.next(esp_random());
        }
      }
    } else {
      g_mqtt.loop();
      if (g_link.mid_packet() && g_mqtt.connected()) {
        // A read timed out inside a message: the rest of it would be read as packet headers. Start again.
        Serial.println("[net] mqtt read stopped mid-message; reconnecting");
        g_mqtt.disconnect();
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
      std::deque<std::string> out;
      float lux = -1.f;
      bool lux_new = false;
      std::string boot;
      {
        std::lock_guard<std::mutex> lock(g_mu);
        out.swap(g_out);
        if (g_boot_new) boot = g_boot_report;
        g_boot_new = false;
        lux = g_lux;
        lux_new = g_lux_new;
        g_lux_new = false;
      }
      for (const auto& m : out) g_mqtt.publish(g_recv_topic.c_str(), m.c_str());
      if (!boot.empty()) g_mqtt.publish(g_boot_topic.c_str(), boot.c_str(), true);
      if (lux_new && lux >= 0.f && lux_report.should_publish(lux, millis())) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%.2f", lux);
        g_mqtt.publish(g_lux_topic.c_str(), buf, true);
      }
      const int duty = g_backlight_duty.load();
      if (duty >= 0) {
        const uint8_t pct = backlight_pct(static_cast<uint8_t>(duty));
        if (backlight_report.should_publish(pct, millis())) {
          char buf[8];
          snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(pct));
          g_mqtt.publish(g_backlight_topic.c_str(), buf, true);
        }
      }
    }
#endif
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

}  // namespace

void net_begin(const PanelConfig& cfg, void (*on_payload)(std::string_view)) {
  g_cfg = cfg;
  g_on_payload = on_payload;
  g_send_topic = send_topic(cfg);
  g_recv_topic = recv_topic(cfg);
  g_lwt_topic = lwt_topic(cfg);
  g_lux_topic = "tele/" + cfg.panel + "/lux";
  g_backlight_topic = "tele/" + cfg.panel + "/backlight";
  g_boot_topic = "tele/" + cfg.panel + "/boot";
  g_image_topic = image_topic(cfg);
  g_client_id = device_id();

#if !defined(NS_P2_ONLY)
  g_mqtt.setBufferSize(kMqttBuffer);
  g_mqtt.setKeepAlive(30);
  g_mqtt.setSocketTimeout(5);
  g_mqtt.setCallback(on_message);
#endif

  WiFi.setHostname(device_id().c_str());
  configTzTime(cfg.tz.c_str(), "pool.ntp.org", "time.nist.gov");
  // Priority 0, the idle task's: PubSubClient waits for each byte of a message in a loop that only yield()s,
  // which gives way to equal or higher priorities. At priority 1 a doorbell frame (up to 60 KB) arriving
  // slowly over a weak link kept core 0's idle task from running for 5 s and the task watchdog reset the board
  // (voice_dev, RSSI -74, 2026-12-14). Wi-Fi and lwIP run at higher priorities, so nothing waits on this.
  xTaskCreatePinnedToCore(net_task, "net", 8192, nullptr, 0, nullptr, 0);
}

void net_loop() {
  std::deque<std::string> in;
  {
    std::lock_guard<std::mutex> lock(g_mu);
    in.swap(g_in);
  }
  if (g_on_payload == nullptr) return;
  for (const auto& p : in) g_on_payload(p);
}

bool net_take_frame(std::string* out) {
  std::lock_guard<std::mutex> lock(g_mu);
  if (!g_frame_new) return false;
  out->swap(g_frame);
  g_frame.clear();
  g_frame_new = false;
  return true;
}

bool net_mqtt_connected() { return g_mqtt_up.load(); }
bool net_wifi_connected() { return g_wifi_up.load(); }
uint32_t net_session() { return g_session.load(); }

void net_publish_event(const std::string& ev) {
  if (!g_mqtt_up) return;  // dropped, never queued across an outage
  std::lock_guard<std::mutex> lock(g_mu);
  if (g_out.size() >= kMaxOutbound) g_out.pop_front();
  g_out.push_back(wrap_custom_recv(ev));
}

int net_rssi() { return g_rssi.load(); }

void net_set_lux_sensor_present(bool present) { g_lux_present = present; }

void net_publish_lux(float lux) {
  if (!g_lux_present) return;
  std::lock_guard<std::mutex> lock(g_mu);
  g_lux = lux;
  g_lux_new = true;
}

void net_report_backlight(uint8_t duty) { g_backlight_duty = duty; }

void net_set_boot_report(const std::string& json) {
  std::lock_guard<std::mutex> lock(g_mu);
  g_boot_report = json;
  g_boot_new = true;
}

std::string net_ip() { return g_ip; }
