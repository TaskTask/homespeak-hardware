// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <dirent.h>
#include <fstream>
#include <string>
#include <vector>

#include "core/icons.h"
#include "core/protocol.h"

void setUp() {}
void tearDown() {}

namespace {

std::vector<std::string> read_lines(const std::string& path) {
  std::vector<std::string> out;
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty()) out.push_back(line);
  }
  return out;
}

std::vector<std::string> fixture_files() {
  std::vector<std::string> out;
  DIR* d = opendir(NS_FIXTURE_DIR);
  if (d == nullptr) return out;
  while (dirent* e = readdir(d)) {
    std::string n = e->d_name;
    if (n.size() > 4 && n.substr(n.size() - 4) == ".txt") out.push_back(std::string(NS_FIXTURE_DIR) + "/" + n);
  }
  closedir(d);
  return out;
}

}  // namespace

static void test_split_keeps_empty_fields() {
  auto v = split_tilde("a~~b");
  TEST_ASSERT_EQUAL(3, v.size());
  TEST_ASSERT_TRUE(v[0] == "a");
  TEST_ASSERT_TRUE(v[1].empty());
  TEST_ASSERT_TRUE(v[2] == "b");
  auto t = split_tilde("a~");
  TEST_ASSERT_EQUAL(2, t.size());
}

static void test_parse_every_fixture_line_known() {
  auto files = fixture_files();
  if (files.empty()) TEST_IGNORE_MESSAGE("no fixtures captured yet (plan Task 2)");
  for (const auto& path : files) {
    for (const auto& line : read_lines(path)) {
      Command c = parse_command(line);
      if (c.kind == CmdKind::Unknown) {
        std::string msg = path + ": " + line.substr(0, 60);
        TEST_FAIL_MESSAGE(msg.c_str());
      }
    }
  }
}

static void test_unknown_keyword() {
  TEST_ASSERT_TRUE(parse_command("bogus~1").kind == CmdKind::Unknown);
  TEST_ASSERT_TRUE(parse_command("").kind == CmdKind::Unknown);
}

static void test_parse_fields_exclude_keyword() {
  Command c = parse_command("dimmode~10~100~6371");
  TEST_ASSERT_TRUE(c.kind == CmdKind::Dimmode);
  TEST_ASSERT_EQUAL(3, c.fields.size());
  TEST_ASSERT_EQUAL_STRING("10", c.fields[0].c_str());
  TEST_ASSERT_TRUE(parse_command("pageType~cardGrid").kind == CmdKind::PageType);
  TEST_ASSERT_TRUE(parse_command("time~22:15~").kind == CmdKind::Time);
  TEST_ASSERT_TRUE(parse_command("entityUpdateDetail2~x").kind == CmdKind::EntityUpdateDetail2);
}

static void test_events_format() {
  TEST_ASSERT_EQUAL_STRING("event,buttonPress2,iid.3,OnOff,1", ev_button("iid.3", "OnOff", "1").c_str());
  TEST_ASSERT_EQUAL_STRING("event,buttonPress2,navigate.c2,button", ev_button("navigate.c2", "button").c_str());
  TEST_ASSERT_EQUAL_STRING("event,pageOpenDetail,popupLight,iid.1", ev_open_detail("popupLight", "iid.1").c_str());
  TEST_ASSERT_EQUAL_STRING("event,sleepReached,cardGrid", ev_sleep_reached("cardGrid").c_str());
  TEST_ASSERT_EQUAL_STRING("event,renderCurrentPage", ev_render_current_page().c_str());
  TEST_ASSERT_EQUAL_STRING("event,frameAck,42", ev_frame_ack(42).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"CustomRecv\":\"a\\\"b\"}", wrap_custom_recv("a\"b").c_str());
  TEST_ASSERT_EQUAL_STRING("{\"CustomRecv\":\"a\\\\b\"}", wrap_custom_recv("a\\b").c_str());
}

static void test_startup_announces_the_device() {
  DeviceInfo d;
  d.firmware = "v1.4-3-gabc1234";
  d.width = 800;
  d.height = 480;
  TEST_ASSERT_EQUAL_STRING(
      "event,startup,55,eu,device=nightstand-screen,fw=v1.4-3-gabc1234,screen=800x480,caps=cardData+touch+doorbell",
      ev_startup(d).c_str());
  d.lux = true;
  d.voice = true;
  d.width = 1024;
  d.height = 600;
  d.board = "waveshare-7b";
  d.reset = "brownout";
  TEST_ASSERT_EQUAL_STRING(
      "event,startup,55,eu,device=nightstand-screen,fw=v1.4-3-gabc1234,screen=1024x600,board=waveshare-7b,"
      "reset=brownout,caps=cardData+touch+doorbell+lux+voice",
      ev_startup(d).c_str());
}

static void test_startup_keeps_the_nspanel_fields_and_clean_values() {
  // An add-on that reads only the first four fields sees an EU NSPanel with display version 55.
  DeviceInfo d;
  d.firmware = "dev,x=y+z\n";
  d.card_data = d.touch = d.doorbell = false;
  TEST_ASSERT_EQUAL_STRING("event,startup,55,eu,device=nightstand-screen,fw=dev_x_y_z", ev_startup(d).c_str());
  const std::string plain = ev_startup(DeviceInfo{});
  TEST_ASSERT_EQUAL_STRING("event,startup,55,eu,device=nightstand-screen,caps=cardData+touch+doorbell", plain.c_str());
}

static void test_handshake_until_page() {
  Handshake h;
  TEST_ASSERT_TRUE(h.should_send_startup(0));
  TEST_ASSERT_FALSE(h.should_send_startup(2000));
  TEST_ASSERT_TRUE(h.should_send_startup(5000));
  h.on_command(parse_command("pageType~screensaver"), 5000);
  TEST_ASSERT_FALSE(h.should_send_startup(10000));
  TEST_ASSERT_FALSE(h.should_send_startup(60000));
}

static void test_new_session_restarts_handshake() {
  // Broker restart: the board's one announce can land before the add-on resubscribes,
  // so a new session must retry until a page arrives.
  Handshake h;
  TEST_ASSERT_TRUE(h.should_send_startup(0));
  h.on_command(parse_command("pageType~screensaver"), 1000);
  TEST_ASSERT_FALSE(h.should_send_startup(2000));
  h.restart();
  TEST_ASSERT_TRUE(h.should_send_startup(3000));
  TEST_ASSERT_FALSE(h.should_send_startup(4000));
  TEST_ASSERT_TRUE(h.should_send_startup(8000));
  h.on_command(parse_command("pageType~cardGrid"), 8500);
  TEST_ASSERT_FALSE(h.should_send_startup(14000));
}

static void test_addon_silence_reannounces() {
  // The add-on sends time~ every minute; three silent minutes means it lost us.
  Handshake h;
  TEST_ASSERT_TRUE(h.should_send_startup(0));
  h.on_command(parse_command("pageType~screensaver"), 1000);
  h.on_command(parse_command("time~09:06~"), 61000);
  TEST_ASSERT_FALSE(h.should_send_startup(61000 + 179000));
  TEST_ASSERT_TRUE(h.should_send_startup(61000 + 181000));
  TEST_ASSERT_FALSE(h.should_send_startup(61000 + 183000));
  TEST_ASSERT_TRUE(h.should_send_startup(61000 + 186000));
}

static void test_pageStartup_restarts_handshake() {
  Handshake h;
  TEST_ASSERT_TRUE(h.should_send_startup(0));
  h.on_command(parse_command("pageType~screensaver"), 500);
  TEST_ASSERT_FALSE(h.should_send_startup(1000));
  std::vector<std::string> lines = read_lines(std::string(NS_FIXTURE_DIR) + "/pagestartup.txt");
  // Until the capture exists, use the line the add-on sends on start (panel.py).
  if (lines.empty()) lines.push_back("pageType~pageStartup");
  for (const auto& l : lines) h.on_command(parse_command(l), 1500);
  TEST_ASSERT_TRUE(h.should_send_startup(2000));
  TEST_ASSERT_FALSE(h.should_send_startup(3000));
  TEST_ASSERT_TRUE(h.should_send_startup(7000));
}

static void test_icon_mapping() {
  TEST_ASSERT_EQUAL_HEX32(0xF06B5, icon_to_mdi(0xE6B4));
  TEST_ASSERT_EQUAL_HEX32(0xF01C9, icon_to_mdi(0xE1C8));
}

static void test_utf8_next() {
  std::string s = "a\xee\x9a\xb4" "b";  // 'a', U+E6B4, 'b'
  size_t i = 0;
  uint32_t cp = 0;
  TEST_ASSERT_TRUE(utf8_next(s, i, cp));
  TEST_ASSERT_EQUAL_HEX32('a', cp);
  TEST_ASSERT_TRUE(utf8_next(s, i, cp));
  TEST_ASSERT_EQUAL_HEX32(0xE6B4, cp);
  TEST_ASSERT_TRUE(utf8_next(s, i, cp));
  TEST_ASSERT_EQUAL_HEX32('b', cp);
  TEST_ASSERT_FALSE(utf8_next(s, i, cp));
  std::string bad = "\xee\x9a";  // truncated sequence
  i = 0;
  TEST_ASSERT_FALSE(utf8_next(bad, i, cp));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_split_keeps_empty_fields);
  RUN_TEST(test_parse_every_fixture_line_known);
  RUN_TEST(test_unknown_keyword);
  RUN_TEST(test_parse_fields_exclude_keyword);
  RUN_TEST(test_events_format);
  RUN_TEST(test_startup_announces_the_device);
  RUN_TEST(test_startup_keeps_the_nspanel_fields_and_clean_values);
  RUN_TEST(test_handshake_until_page);
  RUN_TEST(test_pageStartup_restarts_handshake);
  RUN_TEST(test_new_session_restarts_handshake);
  RUN_TEST(test_addon_silence_reannounces);
  RUN_TEST(test_icon_mapping);
  RUN_TEST(test_utf8_next);
  return UNITY_END();
}
