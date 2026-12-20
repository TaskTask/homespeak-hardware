// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include "core/pairing.h"
#include "core/panel_config.h"

void setUp() {}
void tearDown() {}

namespace {
const char* kPin = "577fea773c74f5fa9ee89f43b9c62a610663e11d9745d66f7a3f0c8e9bb61578";

PanelConfig wifi_only() {
  PanelConfig c;
  c.wifi_ssid = "net";
  c.admin_pass = "admin-secret";
  return c;
}

PairedServer paired() {
  PairedServer p;
  p.url = "wss://10.0.1.175:8766";
  p.token = "tok-0123456789abcdef";
  p.pin = kPin;
  p.name = "Homespeak";
  return p;
}
}  // namespace

static void test_advert() {
  auto a = parse_advert("10.0.1.175", 8766, "1", "577FEA773C74F5FA", "House");
  TEST_ASSERT_TRUE(a.has_value());
  TEST_ASSERT_EQUAL_STRING("577fea773c74f5fa", a->pin16.c_str());
  TEST_ASSERT_EQUAL_STRING("House", a->name.c_str());
  TEST_ASSERT_EQUAL(8766, a->port);
  TEST_ASSERT_EQUAL_STRING("Homespeak", parse_advert("h", 1, "1", "577fea773c74f5fa", "")->name.c_str());
  TEST_ASSERT_FALSE(parse_advert("h", 8766, "2", "577fea773c74f5fa", "x").has_value());  // another version
  TEST_ASSERT_FALSE(parse_advert("h", 8766, "1", "577fea77", "x").has_value());          // short pin
  TEST_ASSERT_FALSE(parse_advert("h", 8766, "1", kPin, "x").has_value());                // the advert has 16
  TEST_ASSERT_FALSE(parse_advert("h", 8766, "1", "577fea773c74f5fz", "x").has_value());  // not hex
  TEST_ASSERT_FALSE(parse_advert("", 8766, "1", "577fea773c74f5fa", "x").has_value());
}

static void test_pins() {
  TEST_ASSERT_TRUE(pin_matches(kPin, "577fea773c74f5fa"));
  TEST_ASSERT_TRUE(pin_matches(kPin, "57:7F:EA:77:3C:74:F5:FA"));
  TEST_ASSERT_TRUE(pin_matches(kPin, kPin));
  TEST_ASSERT_FALSE(pin_matches(kPin, "577fea773c74f5fb"));
  TEST_ASSERT_FALSE(pin_matches(kPin, ""));
  TEST_ASSERT_FALSE(pin_matches(kPin, "577fea77"));
  TEST_ASSERT_FALSE(pin_matches("577fea773c74f5fa", "577fea773c74f5fa"));  // the certificate's is always 64
  TEST_ASSERT_EQUAL_STRING("577f ea77 3c74 f5fa", short_pin_display(kPin).c_str());
  TEST_ASSERT_EQUAL_STRING("577f ea77 3c74 f5fa", short_pin_display("577FEA773C74F5FA").c_str());
  TEST_ASSERT_EQUAL_STRING("", short_pin_display("nope").c_str());
}

static void test_device_id() {
  // From the MAC only: the last three bytes, lower-case hex.
  const uint8_t mac[6] = {0x80, 0xB5, 0x4E, 0xD1, 0xB8, 0x04};
  TEST_ASSERT_EQUAL_STRING("nightstand-d1b804", device_id_from_mac(mac).c_str());
  const uint8_t mac2[6] = {0xAA, 0xBB, 0xCC, 0x0D, 0xEE, 0xFF};
  TEST_ASSERT_EQUAL_STRING("nightstand-0deeff", device_id_from_mac(mac2).c_str());
}

static void test_hello() {
  // The device ID is the hardware id and the suggested name.
  const std::string h = pair_hello("v1.2", "nightstand-ddeeff");
  TEST_ASSERT_EQUAL_STRING(
      "{\"t\":\"hello\",\"proto\":{\"major\":1,\"minor\":1},\"hw\":\"nightstand-ddeeff\",\"kind\":\"display\","
      "\"fw\":\"v1.2\",\"name\":\"nightstand-ddeeff\"}",
      h.c_str());
}

static void test_messages() {
  PairMessage m = parse_pair_message(
      "{\"t\":\"pair.code\",\"code\":\"123456\",\"pin\":\"577FEA773C74F5FA\",\"id\":\"r1\",\"expires_in\":600}");
  TEST_ASSERT_EQUAL(static_cast<int>(PairMessage::Kind::Code), static_cast<int>(m.kind));
  TEST_ASSERT_EQUAL_STRING("123456", m.code.c_str());
  TEST_ASSERT_EQUAL_STRING("577fea773c74f5fa", m.pin.c_str());
  TEST_ASSERT_EQUAL(600, m.expires_s);
  // A code that isn't 6 digits, or a missing pin: not shown.
  TEST_ASSERT_EQUAL(0, static_cast<int>(parse_pair_message("{\"t\":\"pair.code\",\"code\":\"12345\",\"pin\":\"577fea773c74f5fa\"}").kind));
  TEST_ASSERT_EQUAL(0, static_cast<int>(parse_pair_message("{\"t\":\"pair.code\",\"code\":\"12345a\",\"pin\":\"577fea773c74f5fa\"}").kind));
  TEST_ASSERT_EQUAL(0, static_cast<int>(parse_pair_message("{\"t\":\"pair.code\",\"code\":\"123456\"}").kind));

  m = parse_pair_message(std::string("{\"t\":\"pair.ok\",\"token\":\"secret-token\",\"device\":\"bedroom\",\"voice\":null,"
                                     "\"screen\":\"bedroom_left\",\"pin\":\"") + kPin + "\"}");
  TEST_ASSERT_EQUAL(static_cast<int>(PairMessage::Kind::Ok), static_cast<int>(m.kind));
  TEST_ASSERT_EQUAL_STRING("secret-token", m.token.c_str());
  TEST_ASSERT_EQUAL_STRING("bedroom_left", m.screen.c_str());
  TEST_ASSERT_EQUAL_STRING("bedroom", m.device.c_str());
  TEST_ASSERT_EQUAL_STRING(kPin, m.pin.c_str());
  m = parse_pair_message("{\"t\":\"pair.ok\",\"token\":\"t\",\"screen\":null,\"pin\":\"" + std::string(kPin) + "\"}");
  TEST_ASSERT_EQUAL(static_cast<int>(PairMessage::Kind::Ok), static_cast<int>(m.kind));
  TEST_ASSERT_EQUAL_STRING("", m.screen.c_str());  // no display slot: main refuses it
  // pair.ok without the full pin, or without a token: ignored, nothing stored.
  TEST_ASSERT_EQUAL(0, static_cast<int>(parse_pair_message("{\"t\":\"pair.ok\",\"token\":\"t\",\"pin\":\"577fea773c74f5fa\"}").kind));
  TEST_ASSERT_EQUAL(0, static_cast<int>(parse_pair_message("{\"t\":\"pair.ok\",\"pin\":\"" + std::string(kPin) + "\"}").kind));

  TEST_ASSERT_EQUAL(static_cast<int>(PairMessage::Kind::Rejected), static_cast<int>(parse_pair_message("{\"t\":\"pair.rejected\"}").kind));
  TEST_ASSERT_EQUAL(static_cast<int>(PairMessage::Kind::Expired), static_cast<int>(parse_pair_message("{\"t\":\"pair.expired\"}").kind));
  m = parse_pair_message("{\"t\":\"pair.refused\",\"reason\":\"too many waiting\"}");
  TEST_ASSERT_EQUAL(static_cast<int>(PairMessage::Kind::Refused), static_cast<int>(m.kind));
  TEST_ASSERT_EQUAL_STRING("too many waiting", m.reason.c_str());
  TEST_ASSERT_EQUAL(0, static_cast<int>(parse_pair_message("{\"t\":\"pong\"}").kind));
  TEST_ASSERT_EQUAL(0, static_cast<int>(parse_pair_message("not json").kind));
}

static void test_link_plan() {
  PanelConfig c = wifi_only();
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::Discover), static_cast<int>(link_plan(c)));
  TEST_ASSERT_FALSE(plan_runs_panel(c));
  TEST_ASSERT_FALSE(voice_link_settings(c).has_value());

  // A typed server without a token: pair with it.
  c.voice_url = "wss://10.0.1.175:8766";
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::PairTyped), static_cast<int>(link_plan(c)));
  c.voice_url = "ws://10.0.1.175:8765";
  TEST_ASSERT_TRUE(validate(c).has_value());  // pairing only over wss://
  c.voice_url = "wss://10.0.1.175:8766";
  c.voice_pin = "nope";
  TEST_ASSERT_TRUE(validate(c).has_value());

  // Paired: runs the panel on the paired link.
  c = wifi_only();
  c.paired = paired();
  TEST_ASSERT_TRUE(paired_valid(c.paired));
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::Paired), static_cast<int>(link_plan(c)));
  TEST_ASSERT_TRUE(plan_runs_panel(c));
  auto link = voice_link_settings(c);
  TEST_ASSERT_TRUE(link.has_value());
  TEST_ASSERT_TRUE(link->paired);
  TEST_ASSERT_EQUAL_STRING(kPin, link->pin.c_str());
  TEST_ASSERT_EQUAL_STRING("tok-0123456789abcdef", link->token.c_str());

  // A typed URL and token win over the pairing.
  c.mqtt_host = "broker";
  c.panel = "typed_panel";
  c.voice_url = "wss://10.0.0.9:8766";
  c.voice_token = "0123456789abcdef0123";
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::Typed), static_cast<int>(link_plan(c)));
  link = voice_link_settings(c);
  TEST_ASSERT_FALSE(link->paired);
  TEST_ASSERT_EQUAL_STRING("0123456789abcdef0123", link->token.c_str());
  TEST_ASSERT_EQUAL_STRING("wss://10.0.0.9:8766", link->url.c_str());
}

#if !defined(NS_P2_ONLY)
static void test_mqtt_screens_unchanged() {
  // The lab wall: MQTT, no voice. It never discovers or pairs, and its health is MQTT, as before.
  PanelConfig c = wifi_only();
  c.mqtt_host = "broker";
  c.panel = "lab_wall";
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::None), static_cast<int>(link_plan(c)));
  TEST_ASSERT_TRUE(plan_runs_panel(c));
  TEST_ASSERT_FALSE(voice_link_settings(c).has_value());
  TEST_ASSERT_FALSE(ota_image_healthy(c, true, false));
  TEST_ASSERT_TRUE(ota_image_healthy(c, true, true));
  // MQTT and a typed URL with no token is still an error there (the token has always been required beside MQTT).
  c.voice_url = "wss://10.0.1.175:8766";
  TEST_ASSERT_TRUE(validate(c).has_value());
}
#else
static void test_p2_only_has_no_mqtt() {
  // MQTT settings left in NVS by an earlier build are ignored: the screen pairs.
  PanelConfig c = wifi_only();
  c.mqtt_host = "broker";
  c.panel = "lab_wall";
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_FALSE(config_complete(c));
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::Discover), static_cast<int>(link_plan(c)));
  TEST_ASSERT_FALSE(plan_runs_panel(c));
  // A typed server and token still run the panel, with no MQTT (the screen connects as its device ID).
  c.voice_url = "wss://10.0.1.175:8766";
  c.voice_token = "0123456789abcdef0123";
  TEST_ASSERT_FALSE(validate(c).has_value());
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::Typed), static_cast<int>(link_plan(c)));
  TEST_ASSERT_TRUE(plan_runs_panel(c));
  TEST_ASSERT_TRUE(ota_image_healthy(c, true, false, true, true));
  TEST_ASSERT_FALSE(ota_image_healthy(c, true, false, true, false));
}
#endif

static void test_damaged_pairing() {
  PanelConfig c = wifi_only();
  for (int k = 0; k < 4; ++k) {
    PairedServer p = paired();
    if (k == 0) p.url = "ws://10.0.1.175:8765";  // never plain
    if (k == 1) p.token = std::string(129, 'x');  // longer than any token
    if (k == 2) p.pin = "577fea773c74f5fa";  // the short pin is not enough to connect
    if (k == 3) p.pin = "577FEA773C74F5FA9EE89F43B9C62A610663E11D9745D66F7A3F0C8E9BB61578";  // stored lower case only
    TEST_ASSERT_FALSE_MESSAGE(paired_valid(p), std::to_string(k).c_str());
    c.paired = p;
    TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::Discover), static_cast<int>(link_plan(c)));
  }
}

static void test_unauthorized() {
  TEST_ASSERT_TRUE(disconnect_is_unauthorized("WebSocket handshake failed - HTTP 401"));
  TEST_ASSERT_TRUE(disconnect_is_unauthorized("HTTP 401"));
  TEST_ASSERT_FALSE(disconnect_is_unauthorized("WebSocket handshake failed - HTTP 404"));
  TEST_ASSERT_FALSE(disconnect_is_unauthorized("WebSocket handshake failed - HTTP 4010"));
  TEST_ASSERT_FALSE(disconnect_is_unauthorized("WebSocket handshake failed"));
  TEST_ASSERT_FALSE(disconnect_is_unauthorized(""));
}

static void test_pair_again() {
  // The token was refused and Pair again tapped: the token goes, the server and pin stay.
  PanelConfig c = wifi_only();
  c.paired = paired();
  c.paired.token.clear();
  TEST_ASSERT_FALSE(paired_valid(c.paired));
  TEST_ASSERT_TRUE(pair_again_target(c.paired));
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::PairAgain), static_cast<int>(link_plan(c)));
  TEST_ASSERT_FALSE(plan_runs_panel(c));
  TEST_ASSERT_FALSE(voice_link_settings(c).has_value());
  TEST_ASSERT_TRUE(ota_image_healthy(c, true, false));  // still pairing: Wi-Fi is enough
  // A typed server still wins over it.
  c.voice_url = "wss://10.0.0.9:8766";
  TEST_ASSERT_EQUAL(static_cast<int>(LinkPlan::PairTyped), static_cast<int>(link_plan(c)));
  // Only a usable server and full pin count; a paired screen with its token is not a pair-again target.
  PairedServer p = paired();
  TEST_ASSERT_FALSE(pair_again_target(p));
  p.token.clear();
  p.pin = "577fea773c74f5fa";
  TEST_ASSERT_FALSE(pair_again_target(p));
  TEST_ASSERT_FALSE(pair_again_target(PairedServer{}));
}

static void test_health_while_pairing_and_paired() {
  PanelConfig c = wifi_only();
  TEST_ASSERT_TRUE(ota_image_healthy(c, true, false));  // pairing: Wi-Fi is enough
  TEST_ASSERT_FALSE(ota_image_healthy(c, false, false));
  c.paired = paired();
  TEST_ASSERT_FALSE(ota_image_healthy(c, true, false, true, false));  // paired: the link must be up
  TEST_ASSERT_TRUE(ota_image_healthy(c, true, false, true, true));    // and no MQTT is needed
}

static void test_form_keeps_pairing() {
  PanelConfig stored = wifi_only();
  stored.paired = paired();
  PanelConfig form = wifi_only();
  form.admin_pass.clear();
  const PanelConfig out = apply_form(FormMode::Authenticated, stored, form);
  TEST_ASSERT_EQUAL_STRING("tok-0123456789abcdef", out.paired.token.c_str());
  TEST_ASSERT_EQUAL_STRING("", setup_form_model(stored).paired.token.c_str());  // the open portal never sees it
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_advert);
  RUN_TEST(test_pins);
  RUN_TEST(test_device_id);
  RUN_TEST(test_hello);
  RUN_TEST(test_messages);
  RUN_TEST(test_link_plan);
#if !defined(NS_P2_ONLY)
  RUN_TEST(test_mqtt_screens_unchanged);
#else
  RUN_TEST(test_p2_only_has_no_mqtt);
#endif
  RUN_TEST(test_damaged_pairing);
  RUN_TEST(test_unauthorized);
  RUN_TEST(test_pair_again);
  RUN_TEST(test_health_while_pairing_and_paired);
  RUN_TEST(test_form_keeps_pairing);
  return UNITY_END();
}
