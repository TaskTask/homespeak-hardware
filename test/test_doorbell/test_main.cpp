// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <string>

#include "core/doorbell.h"
#include "core/page_model.h"
#include "core/protocol.h"

void setUp() {}
void tearDown() {}

static std::string frame(const std::string& head, size_t jpeg_bytes = 100) {
  std::string s = head;
  s.push_back(static_cast<char>(0xFF));
  s.push_back(static_cast<char>(0xD8));
  s.append(jpeg_bytes - 2, 'x');
  return s;
}

static void test_parse_frame() {
  Frame f;
  const std::string p = frame("17\n");
  TEST_ASSERT_TRUE(parse_frame(p, &f));
  TEST_ASSERT_EQUAL_UINT32(17, f.seq);
  TEST_ASSERT_EQUAL(100, f.jpeg.size());
  TEST_ASSERT_EQUAL_HEX8(0xFF, static_cast<uint8_t>(f.jpeg[0]));
  TEST_ASSERT_TRUE(parse_frame(frame("4294967295\n"), &f));
  TEST_ASSERT_EQUAL_UINT32(4294967295u, f.seq);
}

static void test_parse_frame_rejects() {
  Frame f;
  TEST_ASSERT_FALSE(parse_frame("", &f));
  TEST_ASSERT_FALSE(parse_frame(frame("\n"), &f));             // no seq
  TEST_ASSERT_FALSE(parse_frame(frame("1x\n"), &f));           // not a number
  TEST_ASSERT_FALSE(parse_frame(frame("4294967296\n"), &f));   // past 32 bits
  TEST_ASSERT_FALSE(parse_frame(frame("12345678901\n"), &f));  // too long
  TEST_ASSERT_FALSE(parse_frame("3\nGIF89a....", &f));         // not a JPEG
  TEST_ASSERT_FALSE(parse_frame(frame("3\n", kMaxFrameBytes), &f));  // too big with the header
  TEST_ASSERT_TRUE(parse_frame(frame("3\n", kMaxFrameBytes - 2), &f));
}

static void test_timer() {
  DoorbellTimer t;
  TEST_ASSERT_FALSE(t.due(100000));
  t.start(1000, 30);
  TEST_ASSERT_TRUE(t.armed());
  TEST_ASSERT_FALSE(t.due(30999));
  TEST_ASSERT_TRUE(t.due(31000));
  TEST_ASSERT_FALSE(t.due(40000));  // once
  t.start(0xFFFFF000u, 5);         // across the millis() wrap: 4.4 s, then 6.1 s later
  TEST_ASSERT_FALSE(t.due(0x00000100u));
  TEST_ASSERT_TRUE(t.due(0x00000800u));
  t.start(0, 0);                    // 0 = no timeout
  TEST_ASSERT_FALSE(t.due(1000000));
  t.start(0, 5);
  t.stop();
  TEST_ASSERT_FALSE(t.due(10000));
}

static void test_page_model() {
  PanelState st;
  st.apply(parse_command("pageType~cardDoorbell"));
  TEST_ASSERT_EQUAL_STRING("cardDoorbell", st.page().c_str());
  TEST_ASSERT_FALSE(st.ready());
  st.apply(parse_command("entityUpd~Front door~delete~~~~~~delete~~~~~~45"));
  TEST_ASSERT_TRUE(st.ready());
  TEST_ASSERT_EQUAL_STRING("Front door", st.doorbell().caption.c_str());
  TEST_ASSERT_EQUAL_UINT32(45, st.doorbell().timeout_s);
  // Without the timeout field: the default.
  st.apply(parse_command("pageType~cardDoorbell"));
  st.apply(parse_command("entityUpd~Back door~delete~~~~~~delete~~~~~~"));
  TEST_ASSERT_EQUAL_STRING("Back door", st.doorbell().caption.c_str());
  TEST_ASSERT_EQUAL_UINT32(30, st.doorbell().timeout_s);
  // A new ring is a new view: its revision changes, so the page is drawn afresh.
  const uint32_t rev = st.revision(), view = st.view();
  st.apply(parse_command("pageType~cardDoorbell"));
  TEST_ASSERT_NOT_EQUAL(rev, st.revision());
  TEST_ASSERT_EQUAL_UINT32(view + 1, st.view());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_frame);
  RUN_TEST(test_parse_frame_rejects);
  RUN_TEST(test_timer);
  RUN_TEST(test_page_model);
  return UNITY_END();
}
