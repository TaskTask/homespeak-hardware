// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "board/sd_card.h"
#include "core/card_cache.h"
#include "core/cbor.h"
#include "core/p2.h"
#include "core/page_model.h"
#include "core/screen.h"
#include "core/sha256.h"

void setUp() {}
void tearDown() {}

namespace {

// A card folder in memory, with switches for failures.
struct MemFs : CacheFs {
  std::map<std::string, std::string> files;
  uint64_t free = 8ull << 30;
  bool fail_writes = false, fail_reads = false, fail_list = false;
  bool list(std::vector<std::pair<std::string, uint32_t>>* out) override {
    if (fail_list) return false;
    for (const auto& f : files) out->emplace_back(f.first, static_cast<uint32_t>(f.second.size()));
    return true;
  }
  bool append(const std::string& name, const uint8_t* p, size_t n) override {
    if (fail_writes) return false;
    files[name].append(reinterpret_cast<const char*>(p), n);
    return true;
  }
  bool read(const std::string& name, uint8_t* out, size_t n) override {
    auto it = files.find(name);
    if (fail_reads || it == files.end() || it->second.size() < n) return false;
    std::memcpy(out, it->second.data(), n);
    return true;
  }
  bool rename(const std::string& from, const std::string& to) override {
    auto it = files.find(from);
    if (it == files.end()) return false;
    files[to] = it->second;
    files.erase(it);
    return true;
  }
  bool remove(const std::string& name) override {
    files.erase(name);
    return true;
  }
  uint64_t free_bytes() override { return free; }
};

std::string blob(size_t n, uint8_t seed) {
  std::string s(n, '\0');
  for (size_t i = 0; i < n; ++i) s[i] = static_cast<char>((i * 31 + seed) & 0xFF);
  return s;
}
const uint8_t* u8(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }
CardId id_of(const std::string& s) { return CardId::of(u8(s), s.size()); }

// Sends a whole item in 4 KB chunks; returns the last ack.
uint32_t send_all(CardCache& c, const std::string& s) {
  const CardId id = id_of(s);
  uint32_t off = 0, ack = 0;
  while (off < s.size()) {
    const size_t n = std::min<size_t>(4096, s.size() - off);
    ack = c.put(id, off, u8(s) + off, n);
    if (ack != off + n) return ack;
    off = ack;
  }
  return ack;
}

}  // namespace

void test_sha256_known_vectors() {
  const std::string abc = "abc";
  Sha256 h;
  h.update(u8(abc), 3);
  uint8_t d[32];
  h.finish(d);
  TEST_ASSERT_EQUAL_HEX8(0xba, d[0]);
  TEST_ASSERT_EQUAL_HEX8(0x78, d[1]);
  TEST_ASSERT_EQUAL_HEX8(0xad, d[31]);
  TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223", id_of(abc).hex().c_str());
  TEST_ASSERT_EQUAL_STRING("e3b0c44298fc1c149afbf4c8996fb924", id_of("").hex().c_str());
  // 1,000,000 x 'a', fed in uneven pieces
  std::string a(1000, 'a');
  Sha256 m;
  for (int i = 0; i < 1000; ++i) m.update(u8(a), a.size());
  m.finish(d);
  TEST_ASSERT_EQUAL_HEX8(0xcd, d[0]);
  TEST_ASSERT_EQUAL_HEX8(0xc7, d[1]);
  TEST_ASSERT_EQUAL_HEX8(0xd0, d[31]);
}

void test_id_parse_round_trip() {
  const CardId id = id_of("photo");
  CardId back;
  TEST_ASSERT_TRUE(CardId::parse(id.hex(), &back));
  TEST_ASSERT_TRUE(back == id);
  TEST_ASSERT_FALSE(CardId::parse("ABCDEF0123456789abcdef0123456789", &back));  // upper case
  TEST_ASSERT_FALSE(CardId::parse(id.hex() + ".tmp", &back));
}

void test_attach_cleans_the_folder() {
  MemFs fs;
  const std::string a = blob(5000, 1);
  fs.files[id_of(a).hex()] = a;
  fs.files[id_of(a).hex() + ".tmp"] = "half";
  fs.files["notes.txt"] = "x";
  CardCache c;
  TEST_ASSERT_TRUE(c.attach(&fs));
  TEST_ASSERT_EQUAL(CardCache::kReady, c.status());
  TEST_ASSERT_EQUAL(1, fs.files.size());
  TEST_ASSERT_TRUE(c.has(id_of(a)));
}

void test_attach_fails_cleanly() {
  MemFs fs;
  fs.fail_list = true;
  CardCache c;
  TEST_ASSERT_FALSE(c.attach(&fs));
  TEST_ASSERT_EQUAL(CardCache::kFailed, c.status());
  TEST_ASSERT_FALSE(c.ready());
  TEST_ASSERT_EQUAL(0, c.lacking().size());
  TEST_ASSERT_EQUAL(0, c.put(id_of("x"), 0, u8(std::string("x")), 1));
}

void test_plan_lacking_and_put() {
  MemFs fs;
  CardCache c;
  c.attach(&fs);
  const std::string a = blob(10000, 1), b = blob(9000, 2);
  c.set_plan({{id_of(a), 10000}, {id_of(b), 9000}});
  auto want = c.lacking();
  TEST_ASSERT_EQUAL(2, want.size());
  TEST_ASSERT_TRUE(want[0] == id_of(a));
  TEST_ASSERT_EQUAL(10000, send_all(c, a));
  TEST_ASSERT_TRUE(c.has(id_of(a)));
  TEST_ASSERT_EQUAL(1, fs.files.count(id_of(a).hex()));
  TEST_ASSERT_EQUAL(0, fs.files.count(id_of(a).hex() + ".tmp"));
  want = c.lacking();
  TEST_ASSERT_EQUAL(1, want.size());
  TEST_ASSERT_TRUE(want[0] == id_of(b));
  std::vector<uint8_t> out(CardCache::kMaxItemBytes);
  size_t len = 0;
  TEST_ASSERT_TRUE(c.read(id_of(a), out.data(), out.size(), &len));
  TEST_ASSERT_EQUAL(10000, len);
  TEST_ASSERT_EQUAL_MEMORY(a.data(), out.data(), len);
}

void test_put_repeats_gaps_and_strangers() {
  MemFs fs;
  CardCache c;
  c.attach(&fs);
  const std::string a = blob(10000, 3);
  const CardId id = id_of(a);
  TEST_ASSERT_EQUAL(0, c.put(id, 0, u8(a), 4096));  // not in the plan
  c.set_plan({{id, 10000}});
  TEST_ASSERT_EQUAL(0, c.put(id, 4096, u8(a) + 4096, 4096));  // not started: from the start
  TEST_ASSERT_EQUAL(4096, c.put(id, 0, u8(a), 4096));
  TEST_ASSERT_EQUAL(4096, c.put(id, 0 + 8192, u8(a) + 8192, 1808));  // a gap: resend from 4096
  TEST_ASSERT_EQUAL(8192, c.put(id, 4096, u8(a) + 4096, 4096));
  TEST_ASSERT_EQUAL(8192, c.put(id, 4096, u8(a) + 4096, 4096));  // a repeat
  TEST_ASSERT_EQUAL(10000, c.put(id, 8192, u8(a) + 8192, 1808));
  TEST_ASSERT_EQUAL(10000, c.put(id, 8192, u8(a) + 8192, 1808));  // already held
}

void test_bytes_that_do_not_match_start_again() {
  MemFs fs;
  CardCache c;
  c.attach(&fs);
  const std::string a = blob(6000, 4);
  std::string bad = a;
  bad[100] ^= 1;
  c.set_plan({{id_of(a), 6000}});
  const CardId id = id_of(a);
  TEST_ASSERT_EQUAL(4096, c.put(id, 0, u8(bad), 4096));
  TEST_ASSERT_EQUAL(0, c.put(id, 4096, u8(bad) + 4096, 1904));
  TEST_ASSERT_FALSE(c.has(id));
  TEST_ASSERT_EQUAL(0, fs.files.size());
  TEST_ASSERT_EQUAL(6000, send_all(c, a));
}

void test_new_plan_evicts() {
  MemFs fs;
  CardCache c;
  c.attach(&fs);
  const std::string a = blob(3000, 5), b = blob(3000, 6);
  c.set_plan({{id_of(a), 3000}, {id_of(b), 3000}});
  send_all(c, a);
  send_all(c, b);
  TEST_ASSERT_EQUAL(2, c.held_count());
  c.set_plan({{id_of(b), 3000}});
  TEST_ASSERT_EQUAL(1, c.held_count());
  TEST_ASSERT_EQUAL(1, fs.files.size());
  TEST_ASSERT_FALSE(c.has(id_of(a)));
}

void test_cap_and_free_space() {
  MemFs fs;
  fs.free = CardCache::kReserveBytes + (1u << 20);  // 1 MB above the reserve
  CardCache c;
  c.attach(&fs);
  TEST_ASSERT_EQUAL(1, c.free_mb());
  const std::string a = blob(200000, 7), b = blob(200000, 8), d = blob(200000, 9), e = blob(200000, 10),
                    f = blob(200000, 11), g = blob(200000, 12);
  c.set_plan({{id_of(a), 200000}, {id_of(b), 200000}, {id_of(d), 200000}, {id_of(e), 200000},
              {id_of(f), 200000}, {id_of(g), 200000}});
  TEST_ASSERT_EQUAL(5, c.lacking().size());  // 5 x 200,000 bytes fit in 1 MB, the 6th does not
  fs.free = 1ull << 40;
  TEST_ASSERT_EQUAL(CardCache::kCapBytes >> 20, c.free_mb());  // the 1 GB cap, not the card
  fs.free = 0;
  TEST_ASSERT_EQUAL(0, c.lacking().size());
}

void test_oversized_items_are_not_planned() {
  MemFs fs;
  CardCache c;
  c.attach(&fs);
  CardId big;
  big.b[0] = 1;
  c.set_plan({{big, CardCache::kMaxItemBytes + 1}});
  TEST_ASSERT_EQUAL(0, c.lacking().size());
}

void test_corrupted_on_the_card_is_dropped() {
  MemFs fs;
  CardCache c;
  c.attach(&fs);
  const std::string a = blob(5000, 13);
  c.set_plan({{id_of(a), 5000}});
  send_all(c, a);
  fs.files[id_of(a).hex()][10] ^= 0x40;
  std::vector<uint8_t> out(CardCache::kMaxItemBytes);
  size_t len = 0;
  TEST_ASSERT_FALSE(c.read(id_of(a), out.data(), out.size(), &len));
  TEST_ASSERT_FALSE(c.has(id_of(a)));
  TEST_ASSERT_EQUAL(1, c.lacking().size());
  TEST_ASSERT_TRUE(c.ready());
}

void test_io_failure_detaches() {
  MemFs fs;
  CardCache c;
  c.attach(&fs);
  const std::string a = blob(5000, 14);
  c.set_plan({{id_of(a), 5000}});
  fs.fail_writes = true;
  TEST_ASSERT_EQUAL(0, c.put(id_of(a), 0, u8(a), 4096));
  TEST_ASSERT_EQUAL(CardCache::kFailed, c.status());
  TEST_ASSERT_FALSE(c.ready());
  // Attached again (the card came back): the half-written item is gone and it is lacking.
  fs.fail_writes = false;
  TEST_ASSERT_TRUE(c.attach(&fs));
  c.set_plan({{id_of(a), 5000}});
  TEST_ASSERT_EQUAL(1, c.lacking().size());
  fs.fail_reads = true;
  send_all(c, a);
  std::vector<uint8_t> out(CardCache::kMaxItemBytes);
  size_t len = 0;
  TEST_ASSERT_FALSE(c.read(id_of(a), out.data(), out.size(), &len));
  TEST_ASSERT_EQUAL(CardCache::kFailed, c.status());
}

// ---------------------------------------------------------------- the protocol 2 messages

namespace {

std::vector<std::string> g_sent;
void capture(const std::string& m) { g_sent.push_back(m); }

template <typename F>
std::string cb(F f) {
  std::string s;
  cbor::Writer w(&s);
  f(w);
  return s;
}

std::string plan_msg(const std::vector<std::string>& items) {
  return cb([&](cbor::Writer& w) {
    w.array(3);
    w.uint(p2::kCachePlan);
    w.uint(p2::kSetPhotos);
    w.array(items.size());
    for (const auto& it : items) {
      const CardId id = id_of(it);
      w.array(2);
      w.bytes(id.b, 16);
      w.uint(it.size());
    }
  });
}

std::string put_msg(const std::string& item, uint32_t off, size_t n) {
  return cb([&](cbor::Writer& w) {
    const CardId id = id_of(item);
    w.array(4);
    w.uint(p2::kCachePut);
    w.bytes(id.b, 16);
    w.uint(off);
    w.bytes(u8(item) + off, n);
  });
}

// The last message sent, decoded to its kind and up to four unsigned fields / byte strings.
struct Sent {
  uint32_t kind = 0;
  std::vector<uint32_t> nums;
  std::vector<std::string> bytes;
  uint32_t lacking = 0;
};
Sent last_sent() {
  Sent out;
  TEST_ASSERT_FALSE(g_sent.empty());
  const std::string& m = g_sent.back();
  cbor::Reader r(u8(m), m.size());
  uint32_t n;
  TEST_ASSERT_TRUE(r.read_array(&n));
  TEST_ASSERT_TRUE(r.read_uint(&out.kind));
  for (uint32_t i = 1; i < n; ++i) {
    cbor::Item it;
    TEST_ASSERT_TRUE(r.next(&it));
    if (it.type == cbor::Type::UInt) out.nums.push_back(static_cast<uint32_t>(it.val));
    if (it.type == cbor::Type::Bytes) out.bytes.emplace_back(reinterpret_cast<const char*>(it.data), it.val);
    if (it.type == cbor::Type::Array) {
      out.lacking = static_cast<uint32_t>(it.val);
      for (uint64_t j = 0; j < it.val; ++j) TEST_ASSERT_TRUE(r.skip());
    }
  }
  return out;
}

// Which boards say `cache` in hello: the Sunton 4.3" (SPI) and the Waveshare 7B (1-bit SDMMC, DAT3 on the IO
// expander) have a slot; the CrowPanel 7.0 has none. Run in native-tests (the 4.3") and native-tests-7b.
void test_boards_with_a_card_slot() {
#if defined(NS_BOARD_CROWPANEL_7)
  TEST_ASSERT_FALSE(kHasSdCard);
#else
  TEST_ASSERT_TRUE(kHasSdCard);
#endif
#if defined(NS_BOARD_WAVESHARE_7B)
  TEST_ASSERT_EQUAL(1024, kDisplayWidth);  // the 7B asks for its cache frames at its own size
#endif
}

// The photo page's full-panel buffers: two on the 800x480 boards, one on the 7B, whose PSRAM cannot hold two more
// 1024x600 frames beside its code, rodata and framebuffers (core/screen.h). Two there meant no photo was ever drawn.
void test_photo_buffers_per_board() {
  const long frame = static_cast<long>(kDisplayWidth) * kDisplayHeight * 2;
#if defined(NS_BOARD_WAVESHARE_7B)
  TEST_ASSERT_EQUAL(1, kPhotoBuffers);
  // About 2.56 MB of PSRAM free after the 7B's code, rodata and framebuffers: its photo buffer and the card's read
  // buffer leave over 1 MB of it for TLS, Wi-Fi, LVGL and the live frame.
  TEST_ASSERT_TRUE(2560L * 1024 - (kPhotoBuffers * frame + static_cast<long>(CardCache::kMaxItemBytes)) > 1024L * 1024);
#else
  TEST_ASSERT_EQUAL(2, kPhotoBuffers);
  (void)frame;
#endif
}

// The read buffer holds the largest item the cache takes; the board allocates exactly this once, in PSRAM.
void test_read_buffer_is_256_kb() { TEST_ASSERT_EQUAL_UINT32(256u * 1024u, CardCache::kMaxItemBytes); }

}  // namespace

void test_hello_and_state_without_a_card() {
  g_sent.clear();
  PanelState st;
  P2Session s(&st, capture);
  CardCache card;  // never attached: no card
  s.set_card(&card);
  DeviceInfo d;
  d.cache = true;
  s.set_device(d);
  s.on_link(true, 0);
  TEST_ASSERT_EQUAL(2, g_sent.size());
  TEST_ASSERT_NOT_EQUAL(std::string::npos, g_sent[0].find("cache"));
  const Sent st0 = last_sent();
  TEST_ASSERT_EQUAL(p2::kCacheState, st0.kind);
  TEST_ASSERT_EQUAL(p2::kSetPhotos, st0.nums[0]);
  TEST_ASSERT_EQUAL(CardCache::kNoCard, st0.nums[1]);
  TEST_ASSERT_EQUAL(0, st0.nums[2]);
  // A plan to a screen with no card changes nothing and is answered with the same state.
  const std::string a = blob(5000, 20);
  TEST_ASSERT_EQUAL(0, s.on_message(u8(plan_msg({a})), plan_msg({a}).size(), 10) & P2Session::kRefused);
  TEST_ASSERT_EQUAL(CardCache::kNoCard, last_sent().nums[1]);
  // A photo it does not hold: a miss, so the server sends it live.
  const CardId id = id_of(a);
  const std::string show = cb([&](cbor::Writer& w) {
    w.array(3);
    w.uint(p2::kFrameFromCache);
    w.uint(7);
    w.bytes(id.b, 16);
  });
  TEST_ASSERT_EQUAL(0, s.on_message(u8(show), show.size(), 20) & P2Session::kCardFrame);
  const Sent miss = last_sent();
  TEST_ASSERT_EQUAL(p2::kCacheMiss, miss.kind);
  TEST_ASSERT_EQUAL(7, miss.nums[0]);
}

void test_no_cache_cap_without_support() {
  g_sent.clear();
  PanelState st;
  P2Session s(&st, capture);
  s.on_link(true, 0);
  TEST_ASSERT_EQUAL(1, g_sent.size());  // hello only
  TEST_ASSERT_EQUAL(std::string::npos, g_sent[0].find("cache"));
}

void test_plan_put_and_show_from_the_card() {
  g_sent.clear();
  MemFs fs;
  CardCache card;
  card.attach(&fs);
  PanelState st;
  P2Session s(&st, capture);
  s.set_card(&card);
  DeviceInfo d;
  d.cache = true;
  s.set_device(d);
  s.on_link(true, 0);
  TEST_ASSERT_EQUAL(CardCache::kReady, last_sent().nums[1]);
  const std::string a = blob(9000, 21);
  const std::string plan = plan_msg({a});
  s.on_message(u8(plan), plan.size(), 10);
  Sent state = last_sent();
  TEST_ASSERT_EQUAL(p2::kCacheState, state.kind);
  TEST_ASSERT_EQUAL(1, state.lacking);
  uint32_t off = 0;
  while (off < a.size()) {
    const size_t n = std::min<size_t>(4096, a.size() - off);
    const std::string m = put_msg(a, off, n);
    TEST_ASSERT_EQUAL(0, s.on_message(u8(m), m.size(), 20) & P2Session::kRefused);
    const Sent ack = last_sent();
    TEST_ASSERT_EQUAL(p2::kCacheAck, ack.kind);
    TEST_ASSERT_EQUAL(off + n, ack.nums[0]);
    off = ack.nums[0];
  }
  TEST_ASSERT_TRUE(card.has(id_of(a)));
  const CardId id = id_of(a);
  const std::string show = cb([&](cbor::Writer& w) {
    w.array(3);
    w.uint(p2::kFrameFromCache);
    w.uint(9);
    w.bytes(id.b, 16);
  });
  TEST_ASSERT_TRUE(s.on_message(u8(show), show.size(), 30) & P2Session::kCardFrame);
  uint32_t seq = 0;
  CardId got;
  TEST_ASSERT_TRUE(s.take_card_frame(&seq, &got));
  TEST_ASSERT_EQUAL(9, seq);
  TEST_ASSERT_TRUE(got == id);
  TEST_ASSERT_FALSE(s.take_card_frame(&seq, &got));
}

void test_acks_held_while_busy() {
  g_sent.clear();
  MemFs fs;
  CardCache card;
  card.attach(&fs);
  PanelState st;
  P2Session s(&st, capture);
  s.set_card(&card);
  DeviceInfo d;
  d.cache = true;
  s.set_device(d);
  s.on_link(true, 0);
  const std::string a = blob(9000, 23);
  const std::string plan = plan_msg({a});
  s.on_message(u8(plan), plan.size(), 10);
  s.set_card_busy(true);  // a voice turn starts
  const size_t before = g_sent.size();
  const std::string m = put_msg(a, 0, 4096);
  s.on_message(u8(m), m.size(), 20);
  TEST_ASSERT_EQUAL(before, g_sent.size());  // written, but not acked: the server waits
  TEST_ASSERT_EQUAL(0, card.has(id_of(a)));
  s.set_card_busy(true);
  TEST_ASSERT_EQUAL(before, g_sent.size());
  s.set_card_busy(false);  // the turn is over
  TEST_ASSERT_EQUAL(before + 1, g_sent.size());
  const Sent ack = last_sent();
  TEST_ASSERT_EQUAL(p2::kCacheAck, ack.kind);
  TEST_ASSERT_EQUAL(4096, ack.nums[0]);
  s.set_card_busy(false);
  TEST_ASSERT_EQUAL(before + 1, g_sent.size());  // once
}

void test_key_kept_per_link() {
  g_sent.clear();
  PanelState st;
  P2Session s(&st, capture);
  CardCache card;
  s.set_card(&card);
  s.on_link(true, 0);
  uint8_t k[32];
  TEST_ASSERT_FALSE(s.card_key(k));
  std::string key(32, '\x5a');
  const std::string m = cb([&](cbor::Writer& w) {
    w.array(2);
    w.uint(p2::kCacheKey);
    w.bytes(u8(key), 32);
  });
  s.on_message(u8(m), m.size(), 10);
  TEST_ASSERT_TRUE(s.card_key(k));
  TEST_ASSERT_EQUAL_HEX8(0x5a, k[31]);
  s.on_link(false, 20);
  s.on_link(true, 30);
  TEST_ASSERT_FALSE(s.card_key(k));  // a new link brings a new key
  const std::string short_key = cb([&](cbor::Writer& w) {
    w.array(2);
    w.uint(p2::kCacheKey);
    w.bytes(u8(key), 16);
  });
  TEST_ASSERT_TRUE(s.on_message(u8(short_key), short_key.size(), 40) & P2Session::kRefused);
}

void test_card_detached_mid_item_is_reported() {
  g_sent.clear();
  MemFs fs;
  CardCache card;
  card.attach(&fs);
  PanelState st;
  P2Session s(&st, capture);
  s.set_card(&card);
  DeviceInfo d;
  d.cache = true;
  s.set_device(d);
  s.on_link(true, 0);
  const std::string a = blob(9000, 22);
  const std::string plan = plan_msg({a});
  s.on_message(u8(plan), plan.size(), 10);
  fs.fail_writes = true;
  const std::string m = put_msg(a, 0, 4096);
  s.on_message(u8(m), m.size(), 20);
  const Sent st1 = last_sent();
  TEST_ASSERT_EQUAL(p2::kCacheState, st1.kind);
  TEST_ASSERT_EQUAL(CardCache::kFailed, st1.nums[1]);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_sha256_known_vectors);
  RUN_TEST(test_id_parse_round_trip);
  RUN_TEST(test_attach_cleans_the_folder);
  RUN_TEST(test_attach_fails_cleanly);
  RUN_TEST(test_plan_lacking_and_put);
  RUN_TEST(test_put_repeats_gaps_and_strangers);
  RUN_TEST(test_bytes_that_do_not_match_start_again);
  RUN_TEST(test_new_plan_evicts);
  RUN_TEST(test_cap_and_free_space);
  RUN_TEST(test_oversized_items_are_not_planned);
  RUN_TEST(test_corrupted_on_the_card_is_dropped);
  RUN_TEST(test_io_failure_detaches);
  RUN_TEST(test_hello_and_state_without_a_card);
  RUN_TEST(test_no_cache_cap_without_support);
  RUN_TEST(test_plan_put_and_show_from_the_card);
  RUN_TEST(test_acks_held_while_busy);
  RUN_TEST(test_key_kept_per_link);
  RUN_TEST(test_card_detached_mid_item_is_reported);
  RUN_TEST(test_boards_with_a_card_slot);
  RUN_TEST(test_read_buffer_is_256_kb);
  RUN_TEST(test_photo_buffers_per_board);
  return UNITY_END();
}
