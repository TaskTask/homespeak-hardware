// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <unity.h>

#include <cstring>

#include "core/card_layout.h"

void setUp() {}
void tearDown() {}

namespace {

void entry(uint8_t* s, int i, uint8_t type, uint32_t start, uint32_t n) {
  uint8_t* e = s + 446 + 16 * i;
  e[4] = type;
  for (int k = 0; k < 4; ++k) {
    e[8 + k] = static_cast<uint8_t>(start >> (8 * k));
    e[12 + k] = static_cast<uint8_t>(n >> (8 * k));
  }
}

void sig(uint8_t* s) {
  s[510] = 0x55;
  s[511] = 0xAA;
}

constexpr uint64_t k64GB = 125171712;  // sectors of a "64 GB" card (61119 MB), as the spare's

// The 7B's case: a 15 MB FAT volume first, then a Linux partition, on a much bigger card.
void test_small_fat_then_linux_on_a_big_card() {
  uint8_t s[512] = {};
  s[0] = 0xEB;  // GRUB-style boot code starts with a jump too
  sig(s);
  entry(s, 0, 0x0C, 8192, 30720);       // 15 MB
  entry(s, 1, 0x83, 38912, 7340032);    // 3584 MB
  const CardLayout l = card_layout(s);
  TEST_ASSERT_TRUE(l.mbr);
  TEST_ASSERT_FALSE(l.boot_sector);
  TEST_ASSERT_EQUAL(2, l.count);
  TEST_ASSERT_EQUAL_HEX8(0x0C, l.parts[0].type);
  TEST_ASSERT_EQUAL_UINT32(8192, l.parts[0].start);
  TEST_ASSERT_EQUAL_STRING(
      "card 61119 MB; partitions: 1 FAT32 at 8192, 15 MB; 2 Linux at 38912, 3584 MB; 57516 MB after the last",
      card_layout_line(l, k64GB, 512).c_str());
}

void test_whole_card_fat_boot_sector() {
  uint8_t s[512] = {};
  s[0] = 0xEB;
  s[1] = 0x58;
  s[2] = 0x90;
  s[11] = 0x00;  // 512 bytes per sector
  s[12] = 0x02;
  s[13] = 64;
  std::memcpy(s + 82, "FAT32   ", 8);
  sig(s);
  const CardLayout l = card_layout(s);
  TEST_ASSERT_TRUE(l.boot_sector);
  TEST_ASSERT_FALSE(l.mbr);
  TEST_ASSERT_EQUAL_STRING("card 61119 MB; no partition table, the whole card is one FAT volume",
                           card_layout_line(l, k64GB, 512).c_str());
}

void test_no_signature_and_unknown_types() {
  uint8_t s[512] = {};
  TEST_ASSERT_EQUAL_STRING("card 15 MB; sector 0 holds no partition table",
                           card_layout_line(card_layout(s), 30720, 512).c_str());
  sig(s);
  entry(s, 0, 0xEE, 1, 0xFFFFFFFF);  // a GPT's protective entry
  entry(s, 2, 0xDA, 100, 2048);      // an unnamed type, in the third slot
  const CardLayout l = card_layout(s);
  TEST_ASSERT_EQUAL(2, l.count);
  TEST_ASSERT_EQUAL_STRING("card 1 MB; partitions: 1 GPT at 1, 2097151 MB; 2 0xDA at 100, 1 MB",
                           card_layout_line(l, 2048, 512).c_str());
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_small_fat_then_linux_on_a_big_card);
  RUN_TEST(test_whole_card_fat_boot_sector);
  RUN_TEST(test_no_signature_and_unknown_types);
  return UNITY_END();
}
