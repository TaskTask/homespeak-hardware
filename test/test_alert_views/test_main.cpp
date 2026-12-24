// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Text alerts on the screen (core/alert_views, Homespeak #92): which one takes over, for how long, and the chips.
#include <unity.h>

#include "core/alert_views.h"

void setUp() {}
void tearDown() {}

namespace {

VoiceState linked() {
  VoiceState v;
  v.set_link(true, 0);
  v.apply(R"({"t":"hello","server_time":1000000.0})", 0);
  return v;
}

void notice(VoiceState& v, const char* id, const char* severity, double expires_at = 1003600.0) {
  std::string m = std::string(R"({"t":"notice","id":")") + id + R"(","kind":"alert","severity":")" + severity +
                  R"(","title":"High Wind Warning","text":"Southwest winds","source":"via Home Assistant","expires_at":)" +
                  std::to_string(expires_at) + R"(,"ack":"optional"})";
  v.apply(m, 0);
}

}  // namespace

void banner(VoiceState& v, const char* id, int show_s, const char* severity = "info") {
  std::string m = std::string(R"({"t":"notice","id":")") + id + R"(","kind":"alert","severity":")" + severity +
                  R"(","title":"Steller's Jay","text":"","source":"via Home Assistant","expires_at":1000100.0,)" +
                  R"("ack":"optional","show":"banner","show_s":)" + std::to_string(show_s) + "}";
  v.apply(m, 0);
}

static void test_a_banner_shows_for_its_time_and_is_never_a_chip_or_a_takeover() {
  VoiceState v = linked();
  AlertViews av;
  banner(v, "b", 15);
  TEST_ASSERT_TRUE(v.notices()[0].banner());
  TEST_ASSERT_EQUAL(15, v.notices()[0].show_s);
  av.update(v, 1000);
  TEST_ASSERT_EQUAL_STRING("b", av.banner(v, 1000)->id.c_str());
  TEST_ASSERT_EQUAL(0, AlertViews::chips(v, 1000, nullptr).size());
  TEST_ASSERT_NULL(av.shown(v, 1000, false));
  TEST_ASSERT_NULL(av.urgent(v, 1000));
  TEST_ASSERT_NOT_NULL(av.banner(v, 15999));
  TEST_ASSERT_NULL(av.banner(v, 16000));  // its 15 s are up, before the server's close comes
  // a normal one as a banner isn't a takeover either
  banner(v, "n", 20, "normal");
  av.update(v, 20000);
  TEST_ASSERT_NULL(av.shown(v, 20000, false));
  TEST_ASSERT_EQUAL_STRING("n", av.banner(v, 20000)->id.c_str());
}

static void test_a_tap_dismisses_the_banner_and_a_newer_one_replaces_it() {
  VoiceState v = linked();
  AlertViews av;
  banner(v, "a", 15);
  av.update(v, 0);
  banner(v, "b", 15);
  av.update(v, 2000);
  TEST_ASSERT_EQUAL_STRING("b", av.banner(v, 2000)->id.c_str());  // the newest
  av.dismiss("b");
  TEST_ASSERT_EQUAL_STRING("a", av.banner(v, 2000)->id.c_str());  // the older one is still in its time
  av.dismiss("a");
  TEST_ASSERT_NULL(av.banner(v, 2000));
  v.apply(R"({"t":"notice.close","id":"a"})", 0);
  av.update(v, 3000);
  TEST_ASSERT_NULL(av.banner(v, 3000));
}

static void test_notice_messages() {
  VoiceState v = linked();
  notice(v, "a", "urgent");
  notice(v, "b", "info");
  TEST_ASSERT_EQUAL(2, v.notices().size());
  TEST_ASSERT_EQUAL_STRING("High Wind Warning", v.notices()[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("via Home Assistant", v.notices()[0].source.c_str());
  notice(v, "a", "normal");  // the same id again: replaced in place, not added
  TEST_ASSERT_EQUAL(2, v.notices().size());
  TEST_ASSERT_EQUAL_STRING("normal", v.notices()[0].severity.c_str());
  v.apply(R"({"t":"notice.close","id":"a"})", 0);
  TEST_ASSERT_EQUAL(1, v.notices().size());
  v.apply(R"({"t":"hello","server_time":1000010.0})", 10);  // a new session: the server sends again what is up
  TEST_ASSERT_EQUAL(0, v.notices().size());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"notice.ack\",\"id\":\"a\"}", voice_msg_notice_ack("a").c_str());
}

static void test_urgent_takes_over_until_gone() {
  VoiceState v = linked();
  AlertViews av;
  notice(v, "n", "normal");
  notice(v, "u", "urgent");
  av.update(v, 0);
  TEST_ASSERT_EQUAL_STRING("u", av.urgent(v, 0)->id.c_str());
  av.minimise();  // an urgent alert can't be minimised
  TEST_ASSERT_NOT_NULL(av.urgent(v, 500000));
  v.drop_notice("u");  // Got it
  TEST_ASSERT_NULL(av.urgent(v, 500000));
}

static void test_normal_for_60_s_then_a_chip() {
  VoiceState v = linked();
  AlertViews av;
  notice(v, "n", "normal");
  av.update(v, 1000);
  TEST_ASSERT_EQUAL_STRING("n", av.shown(v, 1000, false)->id.c_str());
  TEST_ASSERT_NULL(av.shown(v, 1000, true));  // a dark room: a chip only
  TEST_ASSERT_NULL(av.shown(v, 1000 + AlertViews::kNormalMs, false));
  const auto chips = AlertViews::chips(v, 1000 + AlertViews::kNormalMs, nullptr);
  TEST_ASSERT_EQUAL(1, chips.size());
  // its chip opens it again, for 15 s from the last touch
  av.open("n", 70000);
  TEST_ASSERT_EQUAL_STRING("n", av.shown(v, 80000, true)->id.c_str());
  av.touch(84000);
  TEST_ASSERT_NOT_NULL(av.shown(v, 98000, false));
  av.update(v, 99000);
  TEST_ASSERT_NULL(av.shown(v, 99000, false));
}

static void test_minimise_and_info_is_a_chip_only() {
  VoiceState v = linked();
  AlertViews av;
  notice(v, "i", "info");
  av.update(v, 0);
  TEST_ASSERT_NULL(av.shown(v, 0, false));
  TEST_ASSERT_EQUAL(1, AlertViews::chips(v, 0, nullptr).size());
  notice(v, "n", "normal");
  av.update(v, 100);
  TEST_ASSERT_EQUAL_STRING("n", av.shown(v, 100, false)->id.c_str());
  av.minimise();
  TEST_ASSERT_NULL(av.shown(v, 200, false));
  TEST_ASSERT_EQUAL(2, AlertViews::chips(v, 200, nullptr).size());  // in the order they came
  TEST_ASSERT_EQUAL_STRING("i", AlertViews::chips(v, 200, nullptr)[0]->id.c_str());
}

static void test_expired_alerts_go() {
  VoiceState v = linked();
  AlertViews av;
  notice(v, "u", "urgent", 1000060.0);
  av.update(v, 0);
  TEST_ASSERT_NOT_NULL(av.urgent(v, 59000));
  TEST_ASSERT_NULL(av.urgent(v, 61000));
  TEST_ASSERT_EQUAL(0, AlertViews::chips(v, 61000, nullptr).size());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_notice_messages);
  RUN_TEST(test_urgent_takes_over_until_gone);
  RUN_TEST(test_normal_for_60_s_then_a_chip);
  RUN_TEST(test_minimise_and_info_is_a_chip_only);
  RUN_TEST(test_expired_alerts_go);
  RUN_TEST(test_a_banner_shows_for_its_time_and_is_never_a_chip_or_a_takeover);
  RUN_TEST(test_a_tap_dismisses_the_banner_and_a_newer_one_replaces_it);
  return UNITY_END();
}
