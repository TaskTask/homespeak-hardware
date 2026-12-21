// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/card_layout.h"

#include <cstdio>
#include <cstring>

namespace {

uint32_t le32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
         static_cast<uint32_t>(p[3]) << 24;
}

const char* type_name(uint8_t t) {
  switch (t) {
    case 0x01: return "FAT12";
    case 0x04: case 0x06: case 0x0E: return "FAT16";
    case 0x0B: case 0x0C: return "FAT32";
    case 0x07: return "exFAT/NTFS";
    case 0x83: return "Linux";
    case 0x82: return "Linux swap";
    case 0xEE: return "GPT";
    default: return nullptr;
  }
}

uint64_t mb(uint64_t sectors, uint32_t sector_size) { return sectors * sector_size >> 20; }

}  // namespace

CardLayout card_layout(const uint8_t* s) {
  CardLayout l;
  if (s[510] != 0x55 || s[511] != 0xAA) return l;
  // A FAT boot sector: a jump, 512..4096 bytes per sector, and "FAT" in its type field (offset 54 for FAT12/16, 82
  // for FAT32). MBR boot code can also start with a jump (GRUB's does), hence the type field too.
  const bool jump = s[0] == 0xEB || s[0] == 0xE9;
  const uint32_t bps = static_cast<uint32_t>(s[11]) | static_cast<uint32_t>(s[12]) << 8;
  const bool fat_tag = std::memcmp(s + 54, "FAT", 3) == 0 || std::memcmp(s + 82, "FAT", 3) == 0;
  if (jump && (bps == 512 || bps == 1024 || bps == 2048 || bps == 4096) && fat_tag) {
    l.boot_sector = true;
    return l;
  }
  for (int i = 0; i < 4; ++i) {
    const uint8_t* e = s + 446 + 16 * i;
    if (e[4] == 0 || le32(e + 12) == 0) continue;
    CardPart& p = l.parts[l.count++];
    p.type = e[4];
    p.start = le32(e + 8);
    p.sectors = le32(e + 12);
  }
  l.mbr = l.count > 0;
  return l;
}

std::string card_layout_line(const CardLayout& l, uint64_t card_sectors, uint32_t sector_size) {
  char b[96];
  std::snprintf(b, sizeof(b), "card %llu MB", static_cast<unsigned long long>(mb(card_sectors, sector_size)));
  std::string out = b;
  if (l.boot_sector) return out + "; no partition table, the whole card is one FAT volume";
  if (!l.mbr) return out + "; sector 0 holds no partition table";
  out += "; partitions:";
  uint64_t used = 0;
  for (int i = 0; i < l.count; ++i) {
    const CardPart& p = l.parts[i];
    const char* n = type_name(p.type);
    char t[8];
    if (n == nullptr) std::snprintf(t, sizeof(t), "0x%02X", p.type);
    std::snprintf(b, sizeof(b), "%s %d %s at %lu, %llu MB", i ? ";" : "", i + 1, n ? n : t,
                  static_cast<unsigned long>(p.start), static_cast<unsigned long long>(mb(p.sectors, sector_size)));
    out += b;
    const uint64_t end = static_cast<uint64_t>(p.start) + p.sectors;
    if (end > used) used = end;
  }
  if (card_sectors > used) {
    std::snprintf(b, sizeof(b), "; %llu MB after the last",
                  static_cast<unsigned long long>(mb(card_sectors - used, sector_size)));
    out += b;
  }
  return out;
}
