// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Read-only SD probe. Never writes to the card: it mounts, reports, reads raw sectors, unmounts.
// Prints no file names (the card may later hold private photos): only counts.
#include <Arduino.h>
#include <SD.h>
#include <SD_MMC.h>
#include <SPI.h>

#include "idf.h"
#include "raw.h"

// Sunton ESP32-8048S043C TF slot (to be confirmed by this probe): CS 10, MOSI 11, SCK 12, MISO 13.
constexpr int kCs = 10, kMosi = 11, kSck = 12, kMiso = 13;

static const char* type_name(uint8_t t) {
  switch (t) { case CARD_MMC: return "MMC"; case CARD_SD: return "SDSC"; case CARD_SDHC: return "SDHC/SDXC";
               case CARD_NONE: return "none"; default: return "unknown"; }
}

static void count_root(fs::FS& fs) {
  File root = fs.open("/");
  if (!root) { Serial.println("[sd]   root: cannot open"); return; }
  int files = 0, dirs = 0;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) { f.isDirectory() ? ++dirs : ++files; f.close(); }
  root.close();
  Serial.printf("[sd]   root: %d files, %d dirs (names not logged)\n", files, dirs);
}

template <typename Card>
static void raw_speed(Card& card, const char* label) {
  uint8_t* buf = (uint8_t*)heap_caps_malloc(512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!buf) return;
  const int kSectors = 2048;  // 1 MB from sector 0
  uint32_t t0 = millis(); int ok = 0;
  for (int s = 0; s < kSectors; ++s) if (card.readRAW(buf, s)) ++ok;
  uint32_t ms = millis() - t0;
  Serial.printf("[sd]   %s raw read: %d/%d sectors in %u ms (%.0f KB/s)\n", label, ok, kSectors, ms,
                ms ? (ok * 512.0 / 1024.0) / (ms / 1000.0) : 0.0);
  heap_caps_free(buf);
}

static void probe_spi(uint32_t hz) {
  Serial.printf("[sd] SPI mode, CS %d MOSI %d SCK %d MISO %d, %u Hz\n", kCs, kMosi, kSck, kMiso, hz);
  SPI.begin(kSck, kMiso, kMosi, kCs);
  // readonly mount: format_if_empty=false is the default; SD.begin never formats.
  if (!SD.begin(kCs, SPI, hz, "/sd", 5, false)) { Serial.println("[sd]   mount FAILED"); SPI.end(); return; }
  Serial.printf("[sd]   type %s, card %llu MB, fs total %llu MB, used %llu MB, sector %u B\n", type_name(SD.cardType()),
                SD.cardSize() >> 20, SD.totalBytes() >> 20, SD.usedBytes() >> 20, (unsigned)SD.sectorSize());
  count_root(SD);
  raw_speed(SD, "SPI");
  SD.end(); SPI.end();
}

static void probe_sdmmc() {
  Serial.printf("[sd] SDMMC 1-bit, CLK %d CMD %d D0 %d (D3/CS %d held high)\n", kSck, kMosi, kMiso, kCs);
  pinMode(kCs, OUTPUT); digitalWrite(kCs, HIGH);
  if (!SD_MMC.setPins(kSck, kMosi, kMiso)) { Serial.println("[sd]   setPins FAILED"); return; }
  if (!SD_MMC.begin("/sdmmc", true /*1-bit*/, false /*no format*/, SDMMC_FREQ_DEFAULT)) {
    Serial.println("[sd]   mount FAILED"); return;
  }
  Serial.printf("[sd]   type %s, card %llu MB, fs total %llu MB, used %llu MB\n", type_name(SD_MMC.cardType()),
                SD_MMC.cardSize() >> 20, SD_MMC.totalBytes() >> 20, SD_MMC.usedBytes() >> 20);
  raw_speed(SD_MMC, "SDMMC");
  SD_MMC.end();
}

static void run() {
  Serial.println("\n[sd] ===== nightstand SD probe (read-only) =====");
  Serial.printf("[sd] PSRAM %u KB free, heap %u KB free\n", ESP.getFreePsram() / 1024, ESP.getFreeHeap() / 1024);
  idf_probe(kCs, kMosi, kSck, kMiso);
  probe_spi(20000000);
  probe_spi(40000000);
  probe_sdmmc();
  Serial.println("[sd] pin levels (10 CS, 11 MOSI, 12 SCK, 13 MISO):");
  const int pins[] = {10, 11, 12, 13};
  pin_levels(pins, 4);
  Serial.println("[sd] raw CMD0, as wired and with MOSI/MISO swapped:");
  raw_cmd0(kCs, kMosi, kSck, kMiso);
  raw_cmd0(kCs, kMiso, kSck, kMosi);
  Serial.println("[sd] ===== done; repeats every 20 s =====");
}

void setup() { Serial.begin(115200); delay(1500); run(); }
void loop() { delay(20000); run(); }
