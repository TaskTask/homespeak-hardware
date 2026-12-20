// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <cstring>
#include <string>

#include "core/fw_offer.h"
#include "fixture.h"

extern "C" {
#include "core/monocypher/monocypher-ed25519.h"
}

void setUp() {}
void tearDown() {}

namespace {

FwCheck check(const char* json, const char* board = "sunton-4.3", const char* variant = "std",
              size_t max = 1 << 20) {
  return fw_check_offer(json, board, variant, max, kTestKey);
}

void test_good_offer() {
  FwCheck c = check(kGood);
  TEST_ASSERT_TRUE_MESSAGE(c.ok, c.error.c_str());
  TEST_ASSERT_EQUAL_STRING("offer-0123456789abcdef", c.offer.id.c_str());
  TEST_ASSERT_EQUAL_STRING("v1.2-3-gabc", c.offer.version.c_str());
  TEST_ASSERT_EQUAL_STRING("/v1/firmware/offer-0123456789abcdef.bin", c.offer.path.c_str());
  TEST_ASSERT_EQUAL_UINT32(kImageSize, c.offer.size);
  TEST_ASSERT_EQUAL_UINT32(7, c.offer.build);
  uint8_t sha[32];
  TEST_ASSERT_TRUE(fw_hex32(kImageSha, sha));
  TEST_ASSERT_EQUAL_MEMORY(sha, c.offer.sha256, 32);
}

void test_refusals() {
  TEST_ASSERT_FALSE(check(kWrongKey).ok);
  TEST_ASSERT_FALSE(check(kTampered).ok);
  TEST_ASSERT_FALSE(check(kWrongSize).ok);
  TEST_ASSERT_FALSE(check(kWrongVersion).ok);
  TEST_ASSERT_FALSE(check(kBadPath).ok);
  TEST_ASSERT_FALSE(check(kNoBuild).ok);
  // The release key doesn't accept what the test key signed.
  TEST_ASSERT_FALSE(fw_check_offer(kGood, "sunton-4.3", "std", 1 << 20).ok);
  // Another board, another variant, an image that doesn't fit.
  TEST_ASSERT_FALSE(check(kGood, "waveshare-7b").ok);
  TEST_ASSERT_FALSE(check(kGood, "sunton-4.3", "p2only").ok);
  TEST_ASSERT_FALSE(check(kGood, "sunton-4.3", "std", 100).ok);
  TEST_ASSERT_FALSE(check("{\"t\":\"fw.cancel\",\"id\":\"x\"}").ok);
  TEST_ASSERT_FALSE(check("not json").ok);
}

// RFC 8032 section 7.1, test 1: the empty message.
void test_rfc8032_vector() {
  uint8_t pub[32], sig[64];
  TEST_ASSERT_TRUE(fw_hex32("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", pub));
  TEST_ASSERT_TRUE(fw_hex32("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155", sig));
  TEST_ASSERT_TRUE(fw_hex32("5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b", sig + 32));
  TEST_ASSERT_EQUAL_INT(0, crypto_ed25519_check(sig, pub, nullptr, 0));
  sig[0] ^= 1;
  TEST_ASSERT_NOT_EQUAL(0, crypto_ed25519_check(sig, pub, nullptr, 0));
}

void test_base64() {
  std::string out;
  TEST_ASSERT_TRUE(fw_base64_decode("aGVsbG8=", &out));
  TEST_ASSERT_EQUAL_STRING("hello", out.c_str());
  TEST_ASSERT_TRUE(fw_base64_decode("", &out));
  TEST_ASSERT_EQUAL(0, out.size());
  TEST_ASSERT_FALSE(fw_base64_decode("aGV*bG8=", &out));
  TEST_ASSERT_FALSE(fw_base64_decode("aG=Vs", &out));
}

void test_messages() {
  TEST_ASSERT_EQUAL_STRING("x1", fw_cancel_id("{\"t\":\"fw.cancel\",\"id\":\"x1\"}").c_str());
  TEST_ASSERT_EQUAL_STRING("", fw_cancel_id("{\"t\":\"fw.offer\",\"id\":\"x1\"}").c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"fw.progress\",\"id\":\"a\",\"pct\":40}", fw_progress_json("a", 40).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"fw.result\",\"id\":\"a\",\"ok\":true}", fw_result_json("a", true).c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"fw.result\",\"id\":\"a\",\"ok\":false,\"error\":\"no\"}",
                           fw_result_json("a", false, "no").c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"fw.state\",\"fw\":\"v2\",\"ota\":\"pending\",\"rolled_back_from\":\"v3\"}",
                           fw_state_json("v2", "pending", "v3").c_str());
  TEST_ASSERT_EQUAL_STRING("{\"t\":\"fw.state\",\"fw\":\"v2\",\"ota\":\"valid\"}",
                           fw_state_json("v2", "valid", "").c_str());
}

void test_http_head() {
  TEST_ASSERT_TRUE(fw_http_head_ok("HTTP/1.1 200 OK\r\nContent-Type: x\r\nContent-Length: 1019\r\n", 1019));
  TEST_ASSERT_TRUE(fw_http_head_ok("HTTP/1.1 200 OK\r\ncontent-length:1019", 1019));
  TEST_ASSERT_FALSE(fw_http_head_ok("HTTP/1.1 200 OK\r\nContent-Length: 1018\r\n", 1019));
  TEST_ASSERT_FALSE(fw_http_head_ok("HTTP/1.1 404 Not Found\r\nContent-Length: 1019\r\n", 1019));
  TEST_ASSERT_FALSE(fw_http_head_ok("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n", 1019));
  TEST_ASSERT_FALSE(fw_http_head_ok("HTTP/1.1 200 OK\r\n", 1019));
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_good_offer);
  RUN_TEST(test_refusals);
  RUN_TEST(test_rfc8032_vector);
  RUN_TEST(test_base64);
  RUN_TEST(test_messages);
  RUN_TEST(test_http_head);
  return UNITY_END();
}
