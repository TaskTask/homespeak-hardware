// Extends esp32-wireless-thermostat's softap_provisioning.cpp with the full
// panel settings form.
#include "board/portal.h"

#include <DNSServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_heap_caps.h>
#include <esp_random.h>

#include "board/config_store.h"
#include "board/restart.h"
#include "board/voice_link.h"
#include "core/voice_state.h"
#include "core/web_guard.h"

namespace {

WebServer s_web(80);
DNSServer s_dns;
bool s_setup = false;
bool s_started = false;
String s_ap_ssid;
String s_ap_pass;
String s_scan_options;
bool s_scan_in_flight = false;
uint32_t s_last_scan_ms = 0;
uint32_t s_reboot_at_ms = 0;
PanelConfig s_current;

const IPAddress kApIp(192, 168, 4, 1);

String esc(String s) {
  s.replace("&", "&amp;");
  s.replace("<", "&lt;");
  s.replace(">", "&gt;");
  s.replace("\"", "&quot;");
  s.replace("'", "&#39;");
  return s;
}
String esc(const std::string& s) { return esc(String(s.c_str())); }

void kick_scan() {
  WiFi.scanNetworks(true, false);
  s_scan_in_flight = true;
  s_last_scan_ms = millis();
}

void poll_scan() {
  if (!s_scan_in_flight) return;
  const int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  s_scan_in_flight = false;
  if (n > 0) {
    String opts;
    for (int i = 0; i < n; ++i) {
      const String ssid = WiFi.SSID(i);
      if (ssid.isEmpty()) continue;
      opts += "<option value=\"" + esc(ssid) + "\">";
    }
    s_scan_options = opts;
  }
  WiFi.scanDelete();
}

String field(const char* label, const char* name, const String& value, const char* type = "text",
             const char* extra = "") {
  String h = "<label>";
  h += label;
  h += "</label><input name=";
  h += name;
  h += " type=";
  h += type;
  h += " value=\"" + value + "\" ";
  h += extra;
  h += ">";
  return h;
}

String form_html(const String& error) {
  const PanelConfig& c = s_current;
  const bool incomplete = !s_setup && !config_complete(c);
  String b =
      "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport "
      "content=\"width=device-width,initial-scale=1\"><title>Nightstand setup</title><style>"
      "body{font-family:sans-serif;margin:1.5rem;max-width:30rem}label{display:block;margin:.8rem 0 .2rem}"
      "input,button{font-size:1rem;width:100%;padding:.5rem;box-sizing:border-box}"
      "button{margin-top:1.2rem;background:#0a7;color:#fff;border:0;border-radius:.3rem}"
      ".err{color:#c00}.hint{color:#888;font-size:.85rem}</style></head><body><h2>Nightstand setup</h2>";
  if (error.length()) b += "<p class=err>" + esc(error) + "</p>";
  if (incomplete) b += "<p><b>Almost done.</b> Fill in the MQTT host and panel name to start the panel.</p>";
  b += "<form method=POST action=/save><datalist id=nets>" + s_scan_options + "</datalist>";
  b += field("Wi-Fi network", "ssid", esc(c.wifi_ssid), "text", "list=nets required");
  b += field("Wi-Fi password", "wpass", "", "password",
             c.wifi_pass.empty() ? "" : "placeholder=\"(unchanged)\"");
  b += field("Admin password (user \"admin\")", "apass", "", "password",
             c.admin_pass.empty() ? "required minlength=8" : "minlength=8 placeholder=\"(unchanged)\"");
  b += "<p class=hint>The admin password protects the settings page, firmware update and screenshots on your "
       "network. You will need it to finish setup there.</p>";
  // In the setup portal everything else is optional: Wi-Fi and the admin password are enough, and the
  // rest can be finished later on the LAN settings page.
  b += s_setup ? "<details><summary>MQTT, panel name and voice (optional, or finish later on your network)</summary>"
               : "<h3>Panel</h3>";
  b += field("MQTT host", "mhost", esc(c.mqtt_host));
  b += field("MQTT port", "mport", String(c.mqtt_port), "number", "min=1 max=65535");
  b += field("MQTT user", "muser", esc(c.mqtt_user));
  b += field("MQTT password", "mpass", "", "password", c.mqtt_pass.empty() ? "" : "placeholder=\"(unchanged)\"");
  b += field("Panel name", "panel", esc(c.panel), "text", "pattern=\"[A-Za-z0-9_-]{1,32}\"");
  b += "<p class=hint>MQTT host and panel name go together; leave both blank to stay on Wi-Fi only. "
       "Topics: cmnd/&lt;panel&gt;/CustomSend and tele/&lt;panel&gt;/RESULT. "
       "Add the same name as a panel in the NSPanel add-on, with model custom.</p>";
  b += field("Time zone (POSIX)", "tz", esc(c.tz));
  b += field("Voice server (optional)", "vurl", esc(c.voice_url), "text", "placeholder=\"wss://host:8766\"");
  b += field("Voice token", "vtok", "", "password", c.voice_token.empty() ? "" : "placeholder=\"(unchanged)\"");
  b += field("Voice certificate pin (SHA-256)", "vpin", esc(c.voice_pin), "text",
             "placeholder=\"blank: the live server's\" spellcheck=false");
  b += "<label>Voice tile beside the clock</label><select name=vtile style=\"font-size:1rem;width:100%;padding:.5rem\">";
  b += String("<option value=sound") + (c.voice_tile == "mute" ? "" : " selected") + ">Sleep sound</option>";
  b += String("<option value=mute") + (c.voice_tile == "mute" ? " selected" : "") + ">Mute button (the satellite's mic)</option>";
  b += "</select>";
  b += "<p class=hint>Token from <code>voice-server token &lt;panel name&gt;</code>. Leave the server blank for no "
       "voice. For wss:// the screen connects only to a server whose certificate has this SHA-256 (from "
       "<code>voice-server tls</code> or the server log's <code>tls:</code> line; colons are fine). Blank uses ";
  b += kVoiceDefaultPin;
  b += ". Plain ws://host:8765 only works while the server still allows it.</p>";
  if (s_setup) b += "</details>";
  if (!s_setup) b += "<p class=hint>Blank password fields keep the stored value.</p>";
  b += "<button type=submit>Save &amp; reboot</button></form>";
  if (!s_setup) {
    b += "<p><a href=/update>Firmware update</a> &middot; <a href=/screenshot>Screenshot</a></p>";
    char mem[200];
    snprintf(mem, sizeof(mem), "Memory: internal heap %u free (lowest %u, largest block %u), PSRAM %u free. ",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    b += "<p class=hint id=status>";
    b += mem;
    b += esc(voice_status());
    b += "</p>";
  }
  b += "</body></html>";
  return b;
}

std::string arg(const char* name) {
  String v = s_web.arg(name);
  v.trim();
  return std::string(v.c_str());
}

void handle_form() {
  if (!portal_guard(false)) return;
  s_web.send(200, "text/html", form_html(""));
}

void handle_save() {
  if (!portal_guard(true)) return;
  PanelConfig form;
  form.wifi_ssid = arg("ssid");
  form.wifi_pass = std::string(s_web.arg("wpass").c_str());  // passwords are not trimmed
  form.mqtt_host = arg("mhost");
  const long port = s_web.arg("mport").toInt();
  form.mqtt_port = (port > 0 && port <= 65535) ? static_cast<uint16_t>(port) : 0;
  form.mqtt_user = arg("muser");
  form.mqtt_pass = std::string(s_web.arg("mpass").c_str());
  form.panel = arg("panel");
  form.tz = arg("tz");
  form.admin_pass = std::string(s_web.arg("apass").c_str());
  form.voice_url = arg("vurl");
  form.voice_token = arg("vtok");
  form.voice_pin = arg("vpin");
  form.voice_tile = arg("vtile");
  if (form.voice_tile.empty()) form.voice_tile = PanelConfig{}.voice_tile;
  if (form.tz.empty()) form.tz = PanelConfig{}.tz;
  PanelConfig merged = apply_form(s_setup ? FormMode::Setup : FormMode::Authenticated, s_current, form);
  if (auto err = validate(merged)) {
    s_current = merged;  // the form never echoes passwords back
    s_web.send(400, "text/html", form_html(err->c_str()));
    return;
  }
  config_save(merged);
  s_web.send(200, "text/html",
             "<html><body><h3>Saved.</h3><p>Rebooting and joining <b>" + esc(merged.wifi_ssid) + "</b>." +
                 (config_complete(merged)
                      ? String("</p>")
                      : String(" Then finish setup at the address shown on the screen (user admin and the "
                               "password you just set).</p>")) +
                 "</body></html>");
  s_reboot_at_ms = millis() + 1500;
}

void handle_not_found();

void register_routes() {
  static const char* kHeaders[] = {"Origin", "Referer"};
  s_web.collectHeaders(kHeaders, 2);
  s_web.on("/", handle_form);
  s_web.on("/config", handle_form);
  s_web.on("/save", HTTP_POST, handle_save);
  s_web.onNotFound(handle_not_found);
  s_web.begin();
}

void handle_not_found() {
  if (s_setup) {
    s_web.sendHeader("Location", String("http://") + kApIp.toString() + "/", true);
    s_web.send(302, "text/plain", "");
  } else {
    s_web.send(404, "text/plain", "not found");
  }
}

}  // namespace

static bool origin_ok() {
  String src = s_web.header("Origin");
  if (src.isEmpty()) src = s_web.header("Referer");
  const String ip = s_setup ? kApIp.toString() : WiFi.localIP().toString();
  return origin_allowed(src.c_str(), s_web.hostHeader().c_str(), ip.c_str());
}

static bool auth_ok() {
  if (s_setup) return true;  // first setup: you are at the device and nothing is stored yet
  return !s_current.admin_pass.empty() && s_web.authenticate("admin", s_current.admin_pass.c_str());
}

bool portal_request_allowed(bool is_post) { return (!is_post || origin_ok()) && auth_ok(); }

bool portal_guard(bool is_post) {
  if (is_post && !origin_ok()) {
    s_web.send(403, "text/plain", "cross-origin request refused");
    return false;
  }
  if (!auth_ok()) {
    s_web.requestAuthentication(DIGEST_AUTH, "nightstand");
    return false;
  }
  return true;
}

WebServer& portal_server() { return s_web; }

void portal_begin_setup() {
  if (s_started) return;
  s_setup = true;
  // Prefill only non-secret fields; stored passwords never reach this open-ish portal.
  PanelConfig stored;
  config_load(stored);
  s_current = setup_form_model(stored);
  WiFi.mode(WIFI_AP_STA);
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  s_ap_ssid = String("nightstand-") + suffix;
  // WPA2 with a fresh passphrase each boot, shown only on the screen: joining
  // proves you are in front of the device.
  s_ap_pass = make_ap_passphrase([]() { return static_cast<uint32_t>(esp_random()); }).c_str();
  WiFi.softAPConfig(kApIp, kApIp, IPAddress(255, 255, 255, 0));
  if (!WiFi.softAP(s_ap_ssid.c_str(), s_ap_pass.c_str())) {
    Serial.println("[portal] softAP failed");
  }
  s_dns.setErrorReplyCode(DNSReplyCode::NoError);
  s_dns.start(53, "*", kApIp);
  register_routes();
  kick_scan();
  s_started = true;
  Serial.printf("[portal] setup AP \"%s\" at http://%s/\n", s_ap_ssid.c_str(), kApIp.toString().c_str());
  // Also on serial: USB access already means you can reflash, so this adds no exposure and lets
  // a computer on the USB cable provision the board without reading the screen.
  Serial.printf("[portal] setup AP passphrase: %s\n", s_ap_pass.c_str());
}

void portal_begin_sta(const PanelConfig& current) {
  if (s_started) return;
  s_setup = false;
  s_current = current;
  register_routes();
  s_started = true;
}

void portal_loop() {
  if (!s_started) return;
  if (s_setup) {
    s_dns.processNextRequest();
    poll_scan();
    if (!s_scan_in_flight && millis() - s_last_scan_ms >= 15000) kick_scan();
  }
  s_web.handleClient();
  if (s_reboot_at_ms != 0 && static_cast<int32_t>(millis() - s_reboot_at_ms) >= 0) {
    Serial.println("[portal] settings saved, rebooting");
    delay(100);
    system_restart("settings");
  }
}

bool portal_setup_active() { return s_setup && s_started; }
String portal_ap_ssid() { return s_ap_ssid; }
String portal_ap_pass() { return s_ap_pass; }
