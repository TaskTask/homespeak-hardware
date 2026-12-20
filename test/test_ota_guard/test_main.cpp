// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <cstring>
#include <string>

#include "core/ota_guard.h"
#include "core/panel_config.h"

void setUp() {}
void tearDown() {}

namespace {

PanelConfig complete() {
  PanelConfig c;
  c.wifi_ssid = "net";
  c.mqtt_host = "broker";
  c.panel = "voice_dev";
  c.admin_pass = "admin-secret";
  return c;
}

void feed(BoardMarkerScanner& s, const std::string& bytes) {
  s.feed(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
}

// The image arrives in chunks of `chunk` bytes, as /update receives it.
BoardMarkerScanner scan(const std::string& image, size_t chunk) {
  BoardMarkerScanner s;
  for (size_t i = 0; i < image.size(); i += chunk) feed(s, image.substr(i, chunk));
  return s;
}

}  // namespace

static void test_health_needs_voice_on_voice_screens() {
  TEST_ASSERT_TRUE(ota_image_healthy(complete(), true, true));
  TEST_ASSERT_FALSE(ota_image_healthy(complete(), true, true, true, false));  // voice screen, link down
  TEST_ASSERT_TRUE(ota_image_healthy(complete(), true, true, true, true));
  TEST_ASSERT_FALSE(ota_image_healthy(complete(), true, false, true, true));  // MQTT down
  // Wi-Fi only (no MQTT settings yet): voice cannot be configured, Wi-Fi is enough.
  PanelConfig wifi_only = complete();
  wifi_only.mqtt_host.clear();
  wifi_only.panel.clear();
  TEST_ASSERT_TRUE(ota_image_healthy(wifi_only, true, false, true, false));
}

static void test_gate_needs_a_minute_without_a_break() {
  OtaConfirmGate g;
  TEST_ASSERT_FALSE(g.update(false, 0));
  TEST_ASSERT_FALSE(g.update(true, 1000));
  TEST_ASSERT_FALSE(g.update(true, 60999));
  TEST_ASSERT_TRUE(g.update(true, 61000));
}

static void test_gate_restarts_after_a_drop() {
  OtaConfirmGate g;
  TEST_ASSERT_FALSE(g.update(true, 0));
  TEST_ASSERT_FALSE(g.update(true, 59000));
  TEST_ASSERT_FALSE(g.update(false, 59500));  // MQTT dropped just before the minute
  TEST_ASSERT_FALSE(g.update(true, 60000));
  TEST_ASSERT_FALSE(g.update(true, 119999));
  TEST_ASSERT_TRUE(g.update(true, 120000));
}

static void test_gate_survives_millis_wrap() {
  OtaConfirmGate g(1000);
  TEST_ASSERT_FALSE(g.update(true, 0xFFFFFF00u));
  TEST_ASSERT_FALSE(g.update(true, 0x100u));
  TEST_ASSERT_TRUE(g.update(true, 0x2F0u));
}

static void test_marker_found_across_chunks() {
  const std::string image = std::string(1000, '\xAA') + "NSBOARD=sunton-4.3;" + std::string(1000, '\0');
  for (size_t chunk : {1u, 3u, 7u, 1436u}) {
    const BoardMarkerScanner s = scan(image, chunk);
    TEST_ASSERT_EQUAL_STRING("sunton-4.3", s.board().c_str());
    TEST_ASSERT_FALSE(s.conflict());
    TEST_ASSERT_EQUAL_STRING("", board_marker_problem(s, "sunton-4.3").c_str());
  }
}

static void test_marker_ignores_the_bare_prefix_and_junk() {
  // The scanner's own prefix constant (NUL-terminated), a format string, a near miss, a repeated N.
  std::string image("NSBOARD=\0", 9);
  image += "NSBOARD=%s;NSBOARD=;NSBOARDX=a;NNSBOARD=crowpanel-7;";
  const BoardMarkerScanner s = scan(image, 5);
  TEST_ASSERT_EQUAL_STRING("crowpanel-7", s.board().c_str());
  TEST_ASSERT_FALSE(s.conflict());
}

static void test_wrong_board_missing_and_conflicting_markers() {
  BoardMarkerScanner s;
  feed(s, "...NSBOARD=waveshare-7b;...");
  TEST_ASSERT_EQUAL_STRING("the image is for waveshare-7b, this board is sunton-4.3",
                           board_marker_problem(s, "sunton-4.3").c_str());

  BoardMarkerScanner none;
  feed(none, "an image from before board markers");
  TEST_ASSERT_TRUE(board_marker_problem(none, "sunton-4.3").find("no board marker") != std::string::npos);

  BoardMarkerScanner two;
  feed(two, "NSBOARD=sunton-4.3;NSBOARD=crowpanel-7;");
  TEST_ASSERT_TRUE(two.conflict());
  TEST_ASSERT_FALSE(board_marker_problem(two, "sunton-4.3").empty());

  BoardMarkerScanner same_twice;
  feed(same_twice, "NSBOARD=sunton-4.3;NSBOARD=sunton-4.3;");
  TEST_ASSERT_FALSE(same_twice.conflict());

  same_twice.reset();
  TEST_ASSERT_EQUAL_STRING("", same_twice.board().c_str());
}

static void test_boot_report_json() {
  BootReport r;
  r.fw = "v1.2-3-gabc";
  r.board = "sunton-4.3";
  r.reset = "panic";
  r.partition = "ota_0";
  r.ota = "valid";
  r.bootloader = "v5.5.2";
  TEST_ASSERT_EQUAL_STRING(
      "{\"fw\":\"v1.2-3-gabc\",\"board\":\"sunton-4.3\",\"reset\":\"panic\",\"partition\":\"ota_0\","
      "\"ota\":\"valid\",\"rolled_back\":false,\"bootloader\":\"v5.5.2\",\"app_rollback\":true}",
      boot_report_json(r).c_str());
  r.rolled_back_from = "v1.2-4-gdef";
  TEST_ASSERT_EQUAL_STRING(
      "{\"fw\":\"v1.2-3-gabc\",\"board\":\"sunton-4.3\",\"reset\":\"panic\",\"partition\":\"ota_0\","
      "\"ota\":\"valid\",\"rolled_back\":true,\"rolled_back_from\":\"v1.2-4-gdef\",\"bootloader\":\"v5.5.2\","
      "\"app_rollback\":true}",
      boot_report_json(r).c_str());
  r.rolled_back_from.clear();
  r.reset = "task_wdt";
  r.watchdog = "cpu0 voice, cpu1 loopTask";
  TEST_ASSERT_EQUAL_STRING(
      "{\"fw\":\"v1.2-3-gabc\",\"board\":\"sunton-4.3\",\"reset\":\"task_wdt\",\"partition\":\"ota_0\","
      "\"ota\":\"valid\",\"rolled_back\":false,\"bootloader\":\"v5.5.2\",\"watchdog\":\"cpu0 voice, cpu1 loopTask\","
      "\"app_rollback\":true}",
      boot_report_json(r).c_str());
  r.watchdog.clear();
  r.reset = "software";
  r.ota = "new";
  r.trial_boots = 2;
  TEST_ASSERT_EQUAL_STRING(
      "{\"fw\":\"v1.2-3-gabc\",\"board\":\"sunton-4.3\",\"reset\":\"software\",\"partition\":\"ota_0\","
      "\"ota\":\"new\",\"rolled_back\":false,\"bootloader\":\"v5.5.2\",\"app_rollback\":true,\"trial_boots\":2}",
      boot_report_json(r).c_str());
}

static void test_boot_report_deliberate_restart() {
  BootReport r;
  r.fw = "abc";
  r.board = "sunton-4.3";
  r.reset = "ota";
  r.reset_hw = "wdt";
  r.partition = "ota_1";
  r.ota = "pending";
  TEST_ASSERT_EQUAL_STRING(
      "{\"fw\":\"abc\",\"board\":\"sunton-4.3\",\"reset\":\"ota\",\"reset_hw\":\"wdt\",\"partition\":\"ota_1\","
      "\"ota\":\"pending\",\"rolled_back\":false,\"bootloader\":\"\",\"app_rollback\":true}",
      boot_report_json(r).c_str());
}

static void test_app_trial_counts_boots_then_rolls_back() {
  AppTrialState st;  // nothing stored yet
  for (uint32_t n = 1; n <= kAppTrialMaxBoots; ++n) {
    const AppTrialStep step = app_trial_on_boot(st, "ota_1", "0c2f5be");
    TEST_ASSERT_EQUAL_UINT32(n, step.store.boots);
    TEST_ASSERT_FALSE(step.roll_back);
    TEST_ASSERT_EQUAL_STRING("ota_1", step.store.slot.c_str());
    TEST_ASSERT_EQUAL_STRING("0c2f5be", step.store.fw.c_str());
    st = step.store;
  }
  const AppTrialStep fourth = app_trial_on_boot(st, "ota_1", "0c2f5be");
  TEST_ASSERT_TRUE(fourth.roll_back);  // three boots, none confirmed
}

static void test_app_trial_restarts_count_for_another_image() {
  AppTrialState st{"ota_1", "0c2f5be", 3};
  const AppTrialStep other_fw = app_trial_on_boot(st, "ota_1", "1111111");
  TEST_ASSERT_EQUAL_UINT32(1, other_fw.store.boots);
  TEST_ASSERT_FALSE(other_fw.roll_back);
  const AppTrialStep other_slot = app_trial_on_boot(st, "ota_0", "0c2f5be");
  TEST_ASSERT_EQUAL_UINT32(1, other_slot.store.boots);
  TEST_ASSERT_FALSE(other_slot.roll_back);
}

namespace {
constexpr uint32_t kNew = 0, kPending = 1, kValid = 2, kInvalid = 3, kAborted = 4, kUndefined = 0xFFFFFFFFu;
OtaDataRecord rec(uint32_t seq, uint32_t state, bool crc_ok = true) {
  OtaDataRecord r;
  r.seq = seq;
  r.state = state;
  r.crc_ok = crc_ok;
  return r;
}
const OtaDataRecord kErased{};
}  // namespace

static void test_rollback_read_from_otadata() {
  // USB flash (boot_app0.bin): one record, nothing failed. Sector 1 holds seq 0 with a bad CRC.
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(1, kUndefined), rec(0, 0xFFFFFFFFu, false)));
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(1, kUndefined), kErased));
  // A good update confirmed: the newest record is valid.
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(1, kUndefined), rec(2, kValid)));
  // The panic build: the bootloader aborted seq 3, so ota_1 (seq 2) runs again.
  TEST_ASSERT_TRUE(ota_running_is_rollback(rec(3, kAborted), rec(2, kValid)));
  // The never-healthy build marked itself invalid at the deadline (Surface3's run on voice_dev: not reported).
  TEST_ASSERT_TRUE(ota_running_is_rollback(rec(3, kInvalid), rec(2, kValid)));
  // Same, straight after a USB flash: the update went to ota_1 (seq 2), ota_0 (seq 1, undefined) runs again.
  TEST_ASSERT_TRUE(ota_running_is_rollback(rec(1, kUndefined), rec(2, kInvalid)));
  // A later good update replaces the failed record's slot, or is newer than it: no longer a rollback.
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(3, kValid), rec(2, kValid)));
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(3, kAborted), rec(4, kValid)));
  // An update on trial is not a rollback (it is the newest and still bootable).
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(2, kValid), rec(3, kPending)));
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(2, kValid), rec(3, kNew)));
  // A failed record with a bad CRC does not count.
  TEST_ASSERT_FALSE(ota_running_is_rollback(rec(3, kInvalid, false), rec(2, kValid)));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_health_needs_voice_on_voice_screens);
  RUN_TEST(test_gate_needs_a_minute_without_a_break);
  RUN_TEST(test_gate_restarts_after_a_drop);
  RUN_TEST(test_gate_survives_millis_wrap);
  RUN_TEST(test_marker_found_across_chunks);
  RUN_TEST(test_marker_ignores_the_bare_prefix_and_junk);
  RUN_TEST(test_wrong_board_missing_and_conflicting_markers);
  RUN_TEST(test_boot_report_json);
  RUN_TEST(test_boot_report_deliberate_restart);
  RUN_TEST(test_app_trial_counts_boots_then_rolls_back);
  RUN_TEST(test_app_trial_restarts_count_for_another_image);
  RUN_TEST(test_rollback_read_from_otadata);
  return UNITY_END();
}
