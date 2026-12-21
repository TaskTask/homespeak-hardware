// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// What a card holds, for the log (board/sd_card.cpp): its whole size from the card itself (CSD) beside sector 0's
// partition table, so a small FAT volume on a big card (a Pi or recovery image layout, say) is told from a small
// card. Read-only: sector 0 is read once after the mount and nothing is written.
#include <cstdint>
#include <string>

struct CardPart {
  uint8_t type = 0;      // the MBR type byte: 0x0B/0x0C FAT32, 0x06/0x0E FAT16, 0x07 exFAT/NTFS, 0x83 Linux
  uint32_t start = 0;    // first sector (LBA)
  uint32_t sectors = 0;  // length in sectors
};

struct CardLayout {
  bool mbr = false;       // sector 0 has a partition table (and is not itself a FAT boot sector)
  bool boot_sector = false;  // sector 0 is a FAT boot sector: the whole card is one volume, no table
  int count = 0;          // used entries
  CardPart parts[4];
};

// Reads a 512-byte sector 0.
CardLayout card_layout(const uint8_t* sector0);
// One line: "card 61119 MB; partitions: 1 FAT32 at 8192, 256 MB; 2 Linux at 532480, 3584 MB; 57279 MB not in any".
std::string card_layout_line(const CardLayout& l, uint64_t card_sectors, uint32_t sector_size);
