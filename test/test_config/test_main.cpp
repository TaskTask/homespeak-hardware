// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/backlight_report.h"
#include "core/lux_report.h"
#include "core/panel_config.h"
#include "core/voice_state.h"
#include "core/web_guard.h"

void setUp() {}
void tearDown() {}

namespace {
PanelConfig good() {
  PanelConfig c;
  c.wifi_ssid = "net";
  c.mqtt_host = "broker";
  c.panel = "nightstand_left";
  c.admin_pass = "admin-secret";
  return c;
}
}  // namespace

static void test_panel_name_rules() {
  PanelConfig c = good();
  TEST_ASSERT_FALSE(validate(c).has_value());
  for (const char* bad : {"", "a/b", "a+b", "a#b", "a b", "123456789012345678901234567890123"}) {
    c.panel = bad;
    TEST_ASSERT_TRUE_MESSAGE(validate(c).has_value(), bad);
  }
  c.panel = "12345678901234567890123456789012";  // 32 chars is fine
  TEST_ASSERT_FALSE(validate(c).has_value());
}

static void test_topics() {
  PanelConfig c = good();
  TEST_ASSERT_EQUAL_STRING("cmnd/nightstand_left/CustomSend", send_topic(c).c_str());
  TEST_ASSERT_EQUAL_STRING("tele/nightstand_left/RESULT", recv_topic(c).c_str());
  TEST_ASSERT_EQUAL_STRING("tele/nightstand_left/LWT", lwt_topic(c).c_str());
  TEST_ASSERT_EQUAL_STRING("cmnd/nightstand_left/Image", image_topic(c).c_str());
}

static void test_requires_ssid_and_host() {
  PanelConfig c = good();
  c.wifi_ssid = "";
  TEST_ASSERT_TRUE(validate(c).has_value());
  c = good();
  c.mqtt_host = "";
  TEST_ASSERT_FALSE(validate(c).has_value());  // no MQTT: the panel name is unused and the screen pairs
  TEST_ASSERT_FALSE(config_complete(c));
  c = good();
  c.mqtt_port = 0;
  TEST_ASSERT_TRUE(validate(c).has_value());
}

static void test_voice_tls_config() {
  PanelConfig c = good();
  c.voice_token = "0123456789abcdef0123";
  c.voice_url = "wss://10.0.1.175:8766";
  TEST_ASSERT_FALSE(validate(c).has_value());  // blank pin: the live server's
  TEST_ASSERT_EQUAL_STRING(kVoiceDefaultPin, voice_pin_for(c)->c_str());
  c.voice_pin = "AB:" "AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB";
  TEST_ASSERT_FALSE(validate(c).has_value());
  std::string ab;
  for (int i = 0; i < 32; ++i) ab += "ab";
  TEST_ASSERT_EQUAL_STRING(ab.c_str(), voice_pin_for(c)->c_str());
  c.voice_pin = "not a pin";
  TEST_ASSERT_TRUE(validate(c).has_value());
  c.voice_url = "ws://10.0.1.175:8765";  // plain: no pin needed or used
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_FALSE(voice_pin_for(c).has_value());
  c.voice_url = "https://10.0.1.175:8766";
  TEST_ASSERT_TRUE(validate(c).has_value());
}

static void test_voice_tile_setting() {
  PanelConfig c = good();
  TEST_ASSERT_EQUAL_STRING("sound", c.voice_tile.c_str());  // the sleep sound unless set
  c.voice_tile = "mute";
  TEST_ASSERT_FALSE(validate(c).has_value());
  c.voice_tile = "ocean";
  TEST_ASSERT_TRUE(validate(c).has_value());
}

static void test_greeting_setting() {
  PanelConfig stored = good();
  TEST_ASSERT_FALSE(stored.greeting);  // off unless turned on, per screen
  PanelConfig form = good();
  form.greeting = true;
  TEST_ASSERT_TRUE(merge_form(stored, form).greeting);  // the form's box decides
  stored.greeting = true;
  form.greeting = false;
  TEST_ASSERT_FALSE(merge_form(stored, form).greeting);
}

static void test_merge_keeps_voice_token_when_moving_to_tls() {
  PanelConfig stored = good();
  stored.voice_url = "ws://10.0.1.175:8765";
  stored.voice_token = "0123456789abcdef0123";
  PanelConfig form = good();
  form.voice_url = "wss://10.0.1.175:8766";
  TEST_ASSERT_EQUAL_STRING("0123456789abcdef0123", merge_form(stored, form).voice_token.c_str());
  form.voice_url = "wss://elsewhere:8766";  // another host: the token is not sent somewhere new
  TEST_ASSERT_TRUE(merge_form(stored, form).voice_token.empty());
  form.voice_url = "ws://10.0.1.175:9999";  // plain, changed: dropped as before
  TEST_ASSERT_TRUE(merge_form(stored, form).voice_token.empty());
}

static void test_merge_keeps_blank_passwords() {
  PanelConfig stored = good();
  stored.wifi_pass = "old-wifi";
  stored.mqtt_pass = "old-mqtt";
  PanelConfig form = good();
  form.wifi_pass = "";
  form.mqtt_pass = "new-mqtt";
  PanelConfig merged = merge_form(stored, form);
  TEST_ASSERT_EQUAL_STRING("old-wifi", merged.wifi_pass.c_str());
  TEST_ASSERT_EQUAL_STRING("new-mqtt", merged.mqtt_pass.c_str());
}

static void test_admin_password_required() {
  PanelConfig c = good();
  c.admin_pass = "";
  TEST_ASSERT_TRUE(validate(c).has_value());
  c.admin_pass = "short";
  TEST_ASSERT_TRUE(validate(c).has_value());  // at least 8 characters
}

static void test_merge_keeps_blank_admin_password() {
  PanelConfig stored = good();
  PanelConfig form = good();
  form.admin_pass = "";
  TEST_ASSERT_EQUAL_STRING("admin-secret", merge_form(stored, form).admin_pass.c_str());
}

static void test_host_change_requires_mqtt_password() {
  PanelConfig stored = good();
  stored.mqtt_user = "panel";
  stored.mqtt_pass = "old-mqtt";
  PanelConfig form = stored;
  form.mqtt_host = "elsewhere";
  form.mqtt_pass = "";
  PanelConfig merged = merge_form(stored, form);
  TEST_ASSERT_EQUAL_STRING("", merged.mqtt_pass.c_str());
  TEST_ASSERT_TRUE(validate(merged).has_value());  // a user with no password is refused
  form.mqtt_pass = "new-mqtt";
  TEST_ASSERT_EQUAL_STRING("new-mqtt", merge_form(stored, form).mqtt_pass.c_str());
}

static void test_ssid_change_drops_wifi_password() {
  PanelConfig stored = good();
  stored.wifi_pass = "old-wifi";
  PanelConfig form = stored;
  form.wifi_ssid = "other-net";
  form.wifi_pass = "";
  TEST_ASSERT_EQUAL_STRING("", merge_form(stored, form).wifi_pass.c_str());
}

static void test_origin_check() {
  // No Origin/Referer (curl, some form posts): allowed; digest auth still applies.
  TEST_ASSERT_TRUE(origin_allowed("", "nightstand.test", "nightstand.test"));
  TEST_ASSERT_TRUE(origin_allowed("http://nightstand.test", "nightstand.test", "nightstand.test"));
  TEST_ASSERT_TRUE(origin_allowed("http://nightstand.test/config", "nightstand.test", "nightstand.test"));
  TEST_ASSERT_TRUE(origin_allowed("http://Nightstand.Local:80/x", "nightstand.local:80", "nightstand.test"));
  TEST_ASSERT_FALSE(origin_allowed("http://evil.example", "nightstand.test", "nightstand.test"));
  TEST_ASSERT_FALSE(origin_allowed("http://nightstand.test.evil.example/", "nightstand.test", "nightstand.test"));
  TEST_ASSERT_FALSE(origin_allowed("null", "nightstand.test", "nightstand.test"));
  TEST_ASSERT_FALSE(origin_allowed("http://nightstand.test:8080", "nightstand.test", "nightstand.test"));
}

static void test_setup_form_model_has_no_secrets() {
  PanelConfig stored = good();
  stored.wifi_pass = "old-wifi";
  stored.mqtt_user = "panel";
  stored.mqtt_pass = "old-mqtt";
  PanelConfig m = setup_form_model(stored);
  TEST_ASSERT_EQUAL_STRING("", m.wifi_pass.c_str());
  TEST_ASSERT_EQUAL_STRING("", m.mqtt_pass.c_str());
  TEST_ASSERT_EQUAL_STRING("", m.admin_pass.c_str());
  TEST_ASSERT_EQUAL_STRING("net", m.wifi_ssid.c_str());  // non-secret fields may prefill
}

static void test_setup_save_never_keeps_stored_passwords() {
  PanelConfig stored = good();
  stored.wifi_pass = "old-wifi";
  stored.mqtt_user = "panel";
  stored.mqtt_pass = "old-mqtt";
  PanelConfig form = stored;
  form.wifi_pass = form.mqtt_pass = form.admin_pass = "";
  PanelConfig out = apply_form(FormMode::Setup, stored, form);
  TEST_ASSERT_EQUAL_STRING("", out.wifi_pass.c_str());
  TEST_ASSERT_EQUAL_STRING("", out.mqtt_pass.c_str());
  TEST_ASSERT_EQUAL_STRING("", out.admin_pass.c_str());
  TEST_ASSERT_TRUE(validate(out).has_value());
  PanelConfig sta = apply_form(FormMode::Authenticated, stored, form);
  TEST_ASSERT_EQUAL_STRING("old-mqtt", sta.mqtt_pass.c_str());
}

static PanelConfig wifi_only() {
  PanelConfig c;
  c.wifi_ssid = "net";
  c.wifi_pass = "wifi-pass";
  c.admin_pass = "admin-secret";
  return c;
}

static void test_wifi_and_admin_password_are_enough() {
  PanelConfig c = wifi_only();
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_FALSE(config_complete(c));  // valid, but runs Wi-Fi only
  TEST_ASSERT_TRUE(config_complete(good()));
}

static void test_wifi_only_still_needs_admin_password() {
  // The LAN settings page must never be open: no Wi-Fi-only save without an admin password.
  PanelConfig c = wifi_only();
  c.admin_pass = "";
  TEST_ASSERT_TRUE(validate(c).has_value());
  TEST_ASSERT_FALSE(config_complete(c));
  c.admin_pass = "short";
  TEST_ASSERT_TRUE(validate(c).has_value());
  c = wifi_only();
  c.wifi_ssid = "";
  TEST_ASSERT_TRUE(validate(c).has_value());
}

static void test_mqtt_host_and_panel_go_together() {
  PanelConfig c = wifi_only();
  c.mqtt_host = "broker";
  TEST_ASSERT_TRUE(validate(c).has_value());  // host without a panel name
  c = wifi_only();
  c.panel = "nightstand_dev";
  // A panel name without a host is only MQTT's topic name, unused: left alone, so a screen set up that way keeps
  // running after an update. It isn't an MQTT screen.
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_FALSE(config_complete(c));
  c.mqtt_host = "broker";
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_TRUE(config_complete(c));
}

static void test_typed_voice_needs_no_panel() {
  // The screen connects as its device ID, so a typed server and token need no panel name.
  PanelConfig c = wifi_only();
  c.voice_url = "ws://10.0.1.175:8765";
  c.voice_token = "0123456789abcdef0123";
  TEST_ASSERT_FALSE(validate(c).has_value());
  c.mqtt_host = "broker";
  c.panel = "nightstand_dev";
  TEST_ASSERT_FALSE(validate(c).has_value());
}

static void test_setup_save_with_wifi_only() {
  // What the SoftAP portal stores when only Wi-Fi and the admin password are filled in.
  PanelConfig form = wifi_only();
  PanelConfig out = apply_form(FormMode::Setup, PanelConfig{}, form);
  TEST_ASSERT_FALSE(validate(out).has_value());
  TEST_ASSERT_FALSE(config_complete(out));
  // Finishing on the LAN page keeps the stored Wi-Fi and admin passwords when left blank.
  PanelConfig lan = out;
  lan.wifi_pass = lan.admin_pass = "";
  lan.mqtt_host = "broker";
  lan.panel = "nightstand_dev";
  PanelConfig done = apply_form(FormMode::Authenticated, out, lan);
  TEST_ASSERT_EQUAL_STRING("wifi-pass", done.wifi_pass.c_str());
  TEST_ASSERT_EQUAL_STRING("admin-secret", done.admin_pass.c_str());
  TEST_ASSERT_TRUE(config_complete(done));
}

static void test_ota_health_without_mqtt() {
  // No MQTT settings yet: Wi-Fi up is healthy, so a fresh image is not rolled back.
  TEST_ASSERT_TRUE(ota_image_healthy(wifi_only(), true, false));
  TEST_ASSERT_FALSE(ota_image_healthy(wifi_only(), false, false));
  // MQTT configured: it must actually connect.
  TEST_ASSERT_FALSE(ota_image_healthy(good(), true, false));
  TEST_ASSERT_TRUE(ota_image_healthy(good(), true, true));
}

static uint32_t g_seq = 0;
static uint32_t seq_rand() { return g_seq++ * 2654435761u; }

static void test_ap_passphrase() {
  const std::string a = make_ap_passphrase(seq_rand);
  const std::string b = make_ap_passphrase(seq_rand);
  TEST_ASSERT_EQUAL(8, a.size());
  TEST_ASSERT_TRUE(a != b);
  for (char ch : a + b) {
    TEST_ASSERT_TRUE_MESSAGE((ch >= 'a' && ch <= 'z') || (ch >= '2' && ch <= '9'), "unexpected character");
    TEST_ASSERT_TRUE(ch != 'l' && ch != 'o');
  }
}

static void test_lux_report_cadence() {
  LuxReport r;
  TEST_ASSERT_TRUE(r.should_publish(5.0f, 0));       // first value always goes out
  TEST_ASSERT_FALSE(r.should_publish(5.2f, 1000));   // < 10% change, < 30 s
  TEST_ASSERT_TRUE(r.should_publish(5.6f, 2000));    // > 10% change
  TEST_ASSERT_FALSE(r.should_publish(5.6f, 20000));
  TEST_ASSERT_TRUE(r.should_publish(5.6f, 32000));   // 30 s since the last publish
  TEST_ASSERT_FALSE(r.should_publish(0.0f + 5.6f, 33000));
  LuxReport z;
  TEST_ASSERT_TRUE(z.should_publish(0.0f, 0));
  TEST_ASSERT_FALSE(z.should_publish(0.0f, 1000));   // zero to zero is no change
  TEST_ASSERT_TRUE(z.should_publish(0.2f, 2000));    // leaving zero is a change
}

static void test_backlight_pct() {
  TEST_ASSERT_EQUAL_UINT8(0, backlight_pct(0));
  TEST_ASSERT_EQUAL_UINT8(1, backlight_pct(1));     // on is never reported as 0
  TEST_ASSERT_EQUAL_UINT8(8, backlight_pct(20));
  TEST_ASSERT_EQUAL_UINT8(50, backlight_pct(128));
  TEST_ASSERT_EQUAL_UINT8(100, backlight_pct(255));
}

static void test_backlight_report_cadence() {
  BacklightReport r;
  TEST_ASSERT_TRUE(r.should_publish(40, 0));         // first value always goes out
  TEST_ASSERT_FALSE(r.should_publish(40, 500));      // unchanged
  TEST_ASSERT_FALSE(r.should_publish(45, 600));      // changed, but within a second of the last publish
  TEST_ASSERT_FALSE(r.should_publish(52, 900));      // still easing
  TEST_ASSERT_TRUE(r.should_publish(60, 1000));      // a second on: the current value goes out
  TEST_ASSERT_FALSE(r.should_publish(60, 2500));     // settled, nothing new
  TEST_ASSERT_TRUE(r.should_publish(61, 2600));      // one point is enough
  TEST_ASSERT_FALSE(r.should_publish(61, 30000));
  TEST_ASSERT_TRUE(r.should_publish(61, 32600));     // 30 s refresh
  TEST_ASSERT_TRUE(r.should_publish(0, 33600));      // going dark
  r.reset();
  TEST_ASSERT_TRUE(r.should_publish(0, 33700));      // new session republishes at once
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_panel_name_rules);
  RUN_TEST(test_topics);
  RUN_TEST(test_requires_ssid_and_host);
  RUN_TEST(test_merge_keeps_blank_passwords);
  RUN_TEST(test_voice_tls_config);
  RUN_TEST(test_voice_tile_setting);
  RUN_TEST(test_greeting_setting);
  RUN_TEST(test_merge_keeps_voice_token_when_moving_to_tls);
  RUN_TEST(test_lux_report_cadence);
  RUN_TEST(test_backlight_pct);
  RUN_TEST(test_backlight_report_cadence);
  RUN_TEST(test_admin_password_required);
  RUN_TEST(test_merge_keeps_blank_admin_password);
  RUN_TEST(test_host_change_requires_mqtt_password);
  RUN_TEST(test_ssid_change_drops_wifi_password);
  RUN_TEST(test_origin_check);
  RUN_TEST(test_setup_form_model_has_no_secrets);
  RUN_TEST(test_setup_save_never_keeps_stored_passwords);
  RUN_TEST(test_ap_passphrase);
  RUN_TEST(test_wifi_and_admin_password_are_enough);
  RUN_TEST(test_wifi_only_still_needs_admin_password);
  RUN_TEST(test_mqtt_host_and_panel_go_together);
  RUN_TEST(test_typed_voice_needs_no_panel);
  RUN_TEST(test_setup_save_with_wifi_only);
  RUN_TEST(test_ota_health_without_mqtt);
  return UNITY_END();
}
