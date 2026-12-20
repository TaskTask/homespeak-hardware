// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "core/cbor.h"

void setUp() {}
void tearDown() {}

namespace {

std::vector<uint8_t> hex(const char* h) {
  std::vector<uint8_t> out;
  auto nib = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
  for (; h[0] && h[1]; h += 2) out.push_back(static_cast<uint8_t>(nib(h[0]) << 4 | nib(h[1])));
  return out;
}

bool valid(const char* h) {
  const auto b = hex(h);
  return cbor::validate(b.data(), b.size());
}

std::string enc(void (*f)(cbor::Writer&)) {
  std::string s;
  cbor::Writer w(&s);
  f(w);
  return s;
}

std::string tohex(const std::string& s) {
  static const char* k = "0123456789abcdef";
  std::string out;
  for (unsigned char c : s) {
    out += k[c >> 4];
    out += k[c & 15];
  }
  return out;
}

}  // namespace

// RFC 8949 appendix A, the subset's part.
static void test_rfc_vectors_validate() {
  const char* ok[] = {"00", "17", "1818", "1864", "1903e8", "1a000f4240", "1b000000e8d4a51000",
                      "1bffffffffffffffff", "20", "3863", "3903e7", "60", "6161", "6449455446", "62225c",
                      "40", "4401020304", "80", "83010203", "8301820203820405",
                      "98190102030405060708090a0b0c0d0e0f101112131415161718181819"};
  for (const char* h : ok) TEST_ASSERT_TRUE_MESSAGE(valid(h), h);
}

static void test_outside_the_subset_is_refused() {
  const char* bad[] = {
      "a0",          // map
      "a10102",      // map
      "c11a514b67b0",  // tag
      "f4", "f5", "f6", "f7",  // false, true, null, undefined
      "f93c00",      // half float
      "fb3ff199999999999a",  // double
      "9fff",        // indefinite array
      "5f42010243030405ff",  // indefinite bytes
      "7f657374726561646d696e67ff",  // indefinite text
      "1c", "1d", "1e", "1f",  // reserved / indefinite uint
      "8201a0",      // a map inside an array
  };
  for (const char* h : bad) TEST_ASSERT_FALSE_MESSAGE(valid(h), h);
}

static void test_truncated_and_trailing_are_refused() {
  TEST_ASSERT_FALSE(valid(""));
  TEST_ASSERT_FALSE(valid("18"));        // head cut short
  TEST_ASSERT_FALSE(valid("1903"));
  TEST_ASSERT_FALSE(valid("64494554"));  // text cut short
  TEST_ASSERT_FALSE(valid("830102"));    // array cut short
  TEST_ASSERT_FALSE(valid("0000"));      // trailing byte
  TEST_ASSERT_FALSE(valid("8001"));
  TEST_ASSERT_FALSE(valid("5bffffffffffffffff00"));  // a length past the end, not a wrap
  TEST_ASSERT_FALSE(valid("9bffffffffffffffff00"));
  TEST_ASSERT_FALSE(valid("9a7fffffff"));  // a count past the end is refused without walking it
  TEST_ASSERT_FALSE(cbor::validate(nullptr, 0));
}

static void test_depth_limit() {
  std::string ok(cbor::kMaxDepth, '\x81');
  ok.push_back('\x00');
  TEST_ASSERT_TRUE(cbor::validate(reinterpret_cast<const uint8_t*>(ok.data()), ok.size()));
  std::string deep(cbor::kMaxDepth + 1, '\x81');
  deep.push_back('\x00');
  TEST_ASSERT_FALSE(cbor::validate(reinterpret_cast<const uint8_t*>(deep.data()), deep.size()));
}

static void test_writer_preferred_heads() {
  TEST_ASSERT_EQUAL_STRING("00", tohex(enc([](cbor::Writer& w) { w.uint(0); })).c_str());
  TEST_ASSERT_EQUAL_STRING("17", tohex(enc([](cbor::Writer& w) { w.uint(23); })).c_str());
  TEST_ASSERT_EQUAL_STRING("1818", tohex(enc([](cbor::Writer& w) { w.uint(24); })).c_str());
  TEST_ASSERT_EQUAL_STRING("1903e8", tohex(enc([](cbor::Writer& w) { w.uint(1000); })).c_str());
  TEST_ASSERT_EQUAL_STRING("1a000f4240", tohex(enc([](cbor::Writer& w) { w.uint(1000000); })).c_str());
  TEST_ASSERT_EQUAL_STRING("1b000000e8d4a51000", tohex(enc([](cbor::Writer& w) { w.uint(1000000000000ull); })).c_str());
  TEST_ASSERT_EQUAL_STRING("20", tohex(enc([](cbor::Writer& w) { w.integer(-1); })).c_str());
  TEST_ASSERT_EQUAL_STRING("3903e7", tohex(enc([](cbor::Writer& w) { w.integer(-1000); })).c_str());
  TEST_ASSERT_EQUAL_STRING("6449455446", tohex(enc([](cbor::Writer& w) { w.text("IETF"); })).c_str());
  TEST_ASSERT_EQUAL_STRING("8301820203820405", tohex(enc([](cbor::Writer& w) {
                                                   w.array(3);
                                                   w.uint(1);
                                                   w.array(2);
                                                   w.uint(2);
                                                   w.uint(3);
                                                   w.array(2);
                                                   w.uint(4);
                                                   w.uint(5);
                                                 })).c_str());
}

// The design's example delta: [4, 2, 7, [[0, 0, "558"]]] = 84 04 02 07 81 83 00 00 63 35 35 38.
static void test_reads_the_design_example_in_place() {
  const auto m = hex("840402078183000063353538");
  TEST_ASSERT_TRUE(cbor::validate(m.data(), m.size()));
  cbor::Reader r(m.data(), m.size());
  uint32_t n, kind, page, seq, changes, len, slot, fid;
  std::string_view v;
  TEST_ASSERT_TRUE(r.read_array(&n));
  TEST_ASSERT_EQUAL(4, n);
  TEST_ASSERT_TRUE(r.read_uint(&kind));
  TEST_ASSERT_TRUE(r.read_uint(&page));
  TEST_ASSERT_TRUE(r.read_uint(&seq));
  TEST_ASSERT_EQUAL(4, kind);
  TEST_ASSERT_EQUAL(2, page);
  TEST_ASSERT_EQUAL(7, seq);
  TEST_ASSERT_TRUE(r.read_array(&changes));
  TEST_ASSERT_TRUE(r.read_array(&len));
  TEST_ASSERT_TRUE(r.read_uint(&slot));
  TEST_ASSERT_TRUE(r.read_uint(&fid));
  TEST_ASSERT_FALSE(r.read_uint(&fid));  // a type mismatch leaves the reader where it was
  TEST_ASSERT_TRUE(r.read_text(&v));
  TEST_ASSERT_EQUAL_STRING_LEN("558", v.data(), 3);
  TEST_ASSERT_TRUE(v.data() > reinterpret_cast<const char*>(m.data()));  // a view into the buffer
  TEST_ASSERT_TRUE(r.at_end());
}

static void test_typed_reads_refuse_out_of_range() {
  const auto big = hex("1b0000000100000000");  // 2^32
  cbor::Reader r(big.data(), big.size());
  uint32_t u;
  int32_t i;
  TEST_ASSERT_FALSE(r.read_uint(&u));
  TEST_ASSERT_FALSE(r.read_int(&i));
  const auto neg = hex("3a7fffffff");  // -2^31
  cbor::Reader r2(neg.data(), neg.size());
  TEST_ASSERT_TRUE(r2.read_int(&i));
  TEST_ASSERT_EQUAL_INT32(INT32_MIN, i);
  const auto neg2 = hex("3a80000000");  // -2^31 - 1
  cbor::Reader r3(neg2.data(), neg2.size());
  TEST_ASSERT_FALSE(r3.read_int(&i));
}

static void test_skip_walks_nested_arrays() {
  // [[1, [2, 3], h'616263'], 7]: skip the first element, then read 7.
  const auto msg = hex("8283018202034361626307");
  TEST_ASSERT_TRUE(cbor::validate(msg.data(), msg.size()));
  cbor::Reader r(msg.data(), msg.size());
  uint32_t n, v;
  TEST_ASSERT_TRUE(r.read_array(&n));
  TEST_ASSERT_TRUE(r.skip());
  TEST_ASSERT_TRUE(r.read_uint(&v));
  TEST_ASSERT_EQUAL(7, v);
  TEST_ASSERT_TRUE(r.at_end());
}

static void test_fnv1a_vectors() {
  TEST_ASSERT_EQUAL_HEX32(0x811c9dc5u, cbor::fnv1a(nullptr, 0));
  TEST_ASSERT_EQUAL_HEX32(0xe40c292cu, cbor::fnv1a(reinterpret_cast<const uint8_t*>("a"), 1));
  TEST_ASSERT_EQUAL_HEX32(0xbf9cf968u, cbor::fnv1a(reinterpret_cast<const uint8_t*>("foobar"), 6));
}

// Fuzz: random bytes and mutated valid messages. validate() must never read out of bounds (run this suite
// under ASan too: tools/protocol2/README.md), and whatever it accepts must skip() to exactly its end.
static void test_fuzz_random_and_mutated() {
  std::mt19937 rng(20261214);
  std::string seed;
  {
    cbor::Writer w(&seed);
    w.array(4);
    w.uint(4);
    w.uint(2);
    w.uint(70000);
    w.array(3);
    for (int i = 0; i < 3; ++i) {
      w.array(3);
      w.uint(static_cast<uint64_t>(i));
      w.uint(9);
      const uint8_t pts[5] = {1, 2, 255, 4, 5};
      w.bytes(pts, sizeof(pts));
    }
  }
  int accepted = 0;
  for (int iter = 0; iter < 200000; ++iter) {
    std::vector<uint8_t> buf;
    if (iter % 2 == 0) {
      const size_t n = rng() % 48;
      for (size_t i = 0; i < n; ++i) buf.push_back(static_cast<uint8_t>(rng()));
    } else {
      buf.assign(seed.begin(), seed.end());
      const int flips = 1 + static_cast<int>(rng() % 4);
      for (int f = 0; f < flips; ++f) {
        const size_t at = rng() % buf.size();
        switch (rng() % 3) {
          case 0:
            buf[at] = static_cast<uint8_t>(rng());
            break;
          case 1:
            buf.resize(at);  // truncate
            break;
          default:
            buf.insert(buf.begin() + static_cast<long>(at), static_cast<uint8_t>(rng()));
        }
        if (buf.empty()) break;
      }
    }
    // A copy of exactly n bytes on the heap, so an overread is caught by ASan.
    std::vector<uint8_t> exact(buf);
    exact.shrink_to_fit();
    const bool ok = cbor::validate(exact.data(), exact.size());
    if (ok) {
      ++accepted;
      cbor::Reader r(exact.data(), exact.size());
      TEST_ASSERT_TRUE(r.skip());
      TEST_ASSERT_TRUE(r.at_end());
    }
  }
  TEST_ASSERT_TRUE(accepted > 0);
  // Every strict prefix of a valid message is refused.
  for (size_t n = 0; n < seed.size(); ++n) {
    TEST_ASSERT_FALSE(cbor::validate(reinterpret_cast<const uint8_t*>(seed.data()), n));
  }
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_rfc_vectors_validate);
  RUN_TEST(test_outside_the_subset_is_refused);
  RUN_TEST(test_truncated_and_trailing_are_refused);
  RUN_TEST(test_depth_limit);
  RUN_TEST(test_writer_preferred_heads);
  RUN_TEST(test_reads_the_design_example_in_place);
  RUN_TEST(test_typed_reads_refuse_out_of_range);
  RUN_TEST(test_skip_walks_nested_arrays);
  RUN_TEST(test_fnv1a_vectors);
  RUN_TEST(test_fuzz_random_and_mutated);
  return UNITY_END();
}
