// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Extends esp32-wireless-thermostat's softap_provisioning.cpp with the full
// panel settings form.
#include "board/portal.h"

#include <DNSServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_heap_caps.h>
#include <esp_random.h>

#include "board/config_store.h"
#include "board/device_id.h"
#include "board/restart.h"
#include "board/sd_card.h"
#include "board/voice_link.h"
#include "core/pairing.h"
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

// The pairing block of the LAN page: who this screen is paired with, and a button to pair again.
String pairing_html(const PanelConfig& c) {
  String b = "<h3>Homespeak</h3>";
  const LinkPlan plan = link_plan(c);
  if (plan == LinkPlan::Typed) {
    b += "<p class=hint>Uses the voice server typed under Advanced (" + esc(c.voice_url) + "), not pairing.</p>";
    return b;
  }
  if (plan == LinkPlan::Paired) {
    b += "<p>Paired with <b>" + esc(c.paired.name) + "</b> at " + esc(c.paired.url) +
         ".<br>Certificate pin <code>" + esc(short_pin_display(c.paired.pin)) + "</code>&hellip;</p>";
    b += "<form method=POST action=/unpair onsubmit=\"return confirm('Forget this pairing and pair again?')\">"
         "<button type=submit style=\"background:#a33\">Forget pairing and pair again</button></form>";
    return b;
  }
  if (plan == LinkPlan::PairAgain) {
    b += "<p>Pairing again with <b>" + esc(c.paired.name) + "</b> at " + esc(c.paired.url) +
         " (its token was refused), only with certificate pin <code>" + esc(short_pin_display(c.paired.pin)) +
         "</code>&hellip;: the screen shows a code to approve on Homespeak's Devices page.</p>";
    b += "<form method=POST action=/unpair onsubmit=\"return confirm('Forget this server too and look for Homespeak "
         "again?')\"><button type=submit style=\"background:#a33\">Forget the server and look again</button></form>";
    return b;
  }
  if (plan == LinkPlan::None) {
    b += "<p class=hint>This screen runs on MQTT (Advanced). To pair it with Homespeak instead, clear the MQTT host "
         "and panel name.</p>";
    return b;
  }
  b += plan == LinkPlan::PairTyped
           ? "<p>Not paired yet: pairing with the server typed under Advanced. The screen shows a code to approve on "
             "Homespeak's Devices page.</p>"
           : "<p>Not paired yet: the screen looks for Homespeak on this network and shows a code to approve on its "
             "Devices page. If it can't find it, type its address under Advanced.</p>";
  return b;
}

String form_html(const String& error) {
  const PanelConfig& c = s_current;
  String b =
      "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport "
      "content=\"width=device-width,initial-scale=1\"><title>Nightstand setup</title><style>"
      "body{font-family:sans-serif;margin:1.5rem;max-width:30rem}label{display:block;margin:.8rem 0 .2rem}"
      "input,button{font-size:1rem;width:100%;padding:.5rem;box-sizing:border-box}"
      "button{margin-top:1.2rem;background:#0a7;color:#fff;border:0;border-radius:.3rem}"
      "summary{margin-top:1.2rem;cursor:pointer;font-weight:bold}"
      ".err{color:#c00}.hint{color:#888;font-size:.85rem}</style></head><body><h2>Nightstand setup</h2>";
  if (error.length()) b += "<p class=err>" + esc(error) + "</p>";
  // The device ID comes from the hardware (board/device_id.h): shown, never a setting.
  b += "<p>Device ID <b>" + esc(device_id()) + "</b><br><span class=hint>From this screen's hardware; it can't be "
       "changed and survives a reset.";
  if (kHasPairing) b += " Give the screen a friendly name on Homespeak's Devices page.";
  b += "</span></p>";
  if (!s_setup && kHasPairing) b += pairing_html(c);
  b += "<form method=POST action=/save><datalist id=nets>" + s_scan_options + "</datalist>";
  if (!s_setup) b += "<h3>Wi-Fi and admin</h3>";
  b += field("Wi-Fi network", "ssid", esc(c.wifi_ssid), "text", "list=nets required");
  b += field("Wi-Fi password", "wpass", "", "password",
             c.wifi_pass.empty() ? "" : "placeholder=\"(unchanged)\"");
  b += field("Admin password (user \"admin\")", "apass", "", "password",
             c.admin_pass.empty() ? "required minlength=8" : "minlength=8 placeholder=\"(unchanged)\"");
  b += "<p class=hint>The admin password protects the settings page, firmware update and screenshots on your "
       "network.";
  if (s_setup && kHasPairing) {
    b += " That's all a new screen needs: once it is on Wi-Fi it finds Homespeak by itself and shows a code to "
         "approve on Homespeak's Devices page.";
  }
  b += "</p>";
  // Everything else is folded away under Advanced: a new screen needs only Wi-Fi and the admin password, then pairs.
  // Open when something there is already set, so a screen set up by hand sees its settings.
  const bool advanced_set = !c.mqtt_host.empty() || !c.voice_url.empty() || (kHasMqtt && !c.panel.empty());
  b += String("<details") + (advanced_set && !s_setup ? " open" : "") +
       "><summary>Advanced (optional)</summary>";
  if (kHasMqtt) {
    b += field("MQTT host", "mhost", esc(c.mqtt_host));
    b += field("MQTT port", "mport", String(c.mqtt_port), "number", "min=1 max=65535");
    b += field("MQTT user", "muser", esc(c.mqtt_user));
    b += field("MQTT password", "mpass", "", "password", c.mqtt_pass.empty() ? "" : "placeholder=\"(unchanged)\"");
  }
  if (kHasMqtt) {
    // Not the screen's identity (that is the device ID): the add-on's name for its MQTT topics.
    b += field("NSPanel add-on panel name (MQTT topics)", "panel", esc(c.panel), "text",
               "pattern=\"[A-Za-z0-9_-]{1,32}\"");
    b += "<p class=hint>Only for a screen run by the NSPanel add-on over MQTT (protocol 1.0): it needs both MQTT host "
         "and panel name; with no MQTT host the screen pairs with Homespeak instead. Topics: cmnd/&lt;panel&gt;/CustomSend and "
         "tele/&lt;panel&gt;/RESULT. Add the same name as a panel in the NSPanel add-on, with model custom.</p>";
  }
  b += field("Time zone (POSIX)", "tz", esc(c.tz));
  b += field("Homespeak / voice server", "vurl", esc(c.voice_url), "text", "placeholder=\"wss://host:8766\"");
  b += field("Voice token", "vtok", "", "password", c.voice_token.empty() ? "" : "placeholder=\"(unchanged)\"");
  if (!s_setup && !c.voice_token.empty()) {
    b += "<label style=\"font-weight:normal\"><input type=checkbox name=vforget value=1 style=\"width:auto\"> "
         "Forget the stored voice token (to pair with the server above instead)</label>";
  }
  b += field("Server certificate pin (SHA-256)", "vpin", esc(c.voice_pin), "text",
             "placeholder=\"blank: see below\" spellcheck=false");
  b += "<label>Voice tile beside the clock</label><select name=vtile style=\"font-size:1rem;width:100%;padding:.5rem\">";
  b += String("<option value=sound") + (c.voice_tile == "mute" ? "" : " selected") + ">Sleep sound</option>";
  b += String("<option value=mute") + (c.voice_tile == "mute" ? " selected" : "") + ">Mute button (the satellite's mic)</option>";
  b += "</select>";
  b += String("<label style=\"font-weight:normal\"><input type=checkbox name=greet value=1 style=\"width:auto\"") +
       (c.greeting ? " checked" : "") +
       "> Greet the room: \"Good morning\" for a few seconds when a tap wakes the screen or the room lights up "
       "(once a morning, afternoon and evening; never at night)</label>";
  b += "<p class=hint>A typed server always wins over the one found on the network. <b>Server only</b> (no token): "
       "the screen pairs with that server; with a pin it pairs only with that certificate, with none it shows the "
       "certificate's short pin to compare on Homespeak's Devices page. <b>Pin only</b>: the screen pairs only with a "
       "Homespeak whose advert and certificate carry that pin. <b>Server and token</b> (a "
       "<code>DEVICE_TOKENS</code> token made for this screen's device ID, which it connects as): no pairing; the "
       "screen connects only to a certificate with this SHA-256 (from <code>voice-server tls</code>; colons are fine), blank meaning ";
  b += kVoiceDefaultPin;
  b += ". Plain ws://host:8765 only works with a token, while the server still allows it.</p>";
  b += "</details>";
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
    b += esc(sd_card_summary());
    b += esc(voice_status());
    b += "</p>";
    if (kHasSdCard) {
      b += "<form method=POST action=/card-format onsubmit=\"return confirm('Erase the whole SD card and format it as "
           "one FAT32 volume for photos? Everything on it, every partition, is lost.')\"><input type=hidden "
           "name=confirm value=ERASE><button type=submit style=\"background:#a33\">Erase and format the SD card"
           "</button></form>";
    }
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
  const long port = s_web.hasArg("mport") ? s_web.arg("mport").toInt() : PanelConfig{}.mqtt_port;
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
  form.greeting = s_web.arg("greet") == "1";
  if (form.tz.empty()) form.tz = PanelConfig{}.tz;
  PanelConfig merged = apply_form(s_setup ? FormMode::Setup : FormMode::Authenticated, s_current, form);
  if (s_web.arg("vforget") == "1" && form.voice_token.empty()) merged.voice_token.clear();
  if (auto err = validate(merged)) {
    s_current = merged;  // the form never echoes passwords back
    s_web.send(400, "text/html", form_html(err->c_str()));
    return;
  }
  config_save(merged);
  s_web.send(200, "text/html",
             "<html><body><h3>Saved.</h3><p>Rebooting and joining <b>" + esc(merged.wifi_ssid) + "</b>." +
                 (plan_runs_panel(merged) ? String("</p>")
                  : !kHasPairing
                      ? String(" Then finish setup at the address shown on the screen (user admin and the "
                               "password you just set).</p>")
                      : String(" Then it looks for Homespeak and shows a code to approve on Homespeak's Devices "
                               "page. Its settings page is at the address shown on the screen (user admin and the "
                               "password you just set).</p>")) +
                 "</body></html>");
  s_reboot_at_ms = millis() + 1500;
}

// Forgets the paired server (token and pin) and restarts into pairing. Never done by itself: a changed certificate
// only stops the link until someone asks for this (here, or "Pair again" on the screen).
void handle_unpair() {
  if (!portal_guard(true)) return;
  config_save_paired(PairedServer{});
  Serial.println("[portal] pairing forgotten; pairing again");
  s_web.send(200, "text/html",
             "<html><body><h3>Pairing forgotten.</h3><p>Rebooting. The screen then looks for Homespeak and shows a "
             "new code to approve on its Devices page.</p></body></html>");
  s_reboot_at_ms = millis() + 1500;
}

// The SD card's erase and format (board/sd_card.h): admin only, a POST with confirm=ERASE, never on its own.
void handle_card_format() {
  if (!portal_guard(true)) return;
  if (s_web.arg("confirm") != "ERASE") {
    s_web.send(400, "text/plain", "confirm=ERASE is required: this erases the whole SD card");
    return;
  }
  if (!sd_card_format()) {
    s_web.send(409, "text/plain", "no SD card slot, or a format is already under way");
    return;
  }
  Serial.println("[portal] SD card erase and format asked");
  s_web.send(200, "text/html",
             "<html><body><h3>Erasing and formatting the SD card.</h3><p>It takes up to a minute; the card's state "
             "is on the <a href=/>settings page</a>.</p></body></html>");
}

void handle_not_found();

void register_routes() {
  static const char* kHeaders[] = {"Origin", "Referer"};
  s_web.collectHeaders(kHeaders, 2);
  s_web.on("/", handle_form);
  s_web.on("/config", handle_form);
  s_web.on("/save", HTTP_POST, handle_save);
  if (!s_setup) s_web.on("/unpair", HTTP_POST, handle_unpair);
  if (!s_setup && kHasSdCard) s_web.on("/card-format", HTTP_POST, handle_card_format);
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
