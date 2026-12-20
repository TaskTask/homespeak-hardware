// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The SD card under the photo cache (core/card_cache.h, docs/plans/2026-12-18-sd-cache.md), on two boards:
// - Sunton 4.3": SPI on GPIO 10 CS, 11 MOSI, 12 SCK, 13 MISO, free of the panel, touch and light sensor.
// - Waveshare 7B: 1-bit SDMMC on GPIO 12 CLK, 11 CMD, 13 D0, as Waveshare's own SD demo (07_SD) drives it. The card's
//   DAT3/CS pin is the IO expander's EXIO4, which stays high from io_expander_begin() on (a card that sees DAT3 high
//   at its first command answers in SD mode). GPIO 10 is the panel's B7 line on this board, so SPI with a GPIO CS is
//   not possible, and SD mode needs no chip select at all: nothing here touches the I2C bus or the expander.
// The CrowPanel 7.0 has no slot.
//
// Mounting runs in its own low-priority task, never in setup() or the main loop, so a missing, slow or broken card
// can't hold up boot, the panel or the link, and nothing about the card can restart the board. A card that is not
// there or does not mount is tried again after 30 s, 2 min, 10 min and then every 10 min, so a card pushed in later
// is found without a reboot. (On 2026-12-18 the spare's card answered only after a power cycle; a retry also sends
// the card's reset command, which covers a card that is merely confused, but not one that needs its power cut.)
// The firmware never formats a card: one with no FAT filesystem is reported as unsupported and left alone.
#include <cstdint>

#include "core/card_cache.h"

#if !defined(NS_BOARD_CROWPANEL_7)
inline constexpr bool kHasSdCard = true;
#else
inline constexpr bool kHasSdCard = false;
#endif

// Starts the mount task (does nothing on a board without a slot).
void sd_card_begin();
// Call every pass of the main loop: attaches the cache to a card that just mounted, and detaches it (and unmounts,
// so the task tries again) after the cache had a read or write fail. True when the cache's status changed.
bool sd_card_loop(CardCache* cache);
// The card's state for the status page and the log.
const char* sd_card_state();
