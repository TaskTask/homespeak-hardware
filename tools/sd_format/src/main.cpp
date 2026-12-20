// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// One-off: formats the spare 4.3"'s SD card as FAT32, then mounts it and reports. Run only with Ryan's OK
// (2026-12-18: the card came with no filesystem this firmware mounts; docs/plans/2026-12-18-sd-cache.md).
//
// It formats only when the card does not mount as it is, so a second boot of this image (or a card that is
// already FAT) never formats again. Before formatting it waits 15 s, logging a countdown: pull USB power to stop.
// After the mount it writes one 256 KB test file, reads it back, deletes it, and reports the times. No other
// files are written; nothing is read from the card but its boot sector and the test file.
#include <Arduino.h>
#include <driver/sdspi_host.h>
#include <driver/spi_common.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>

#include <cstdio>
#include <sys/stat.h>

constexpr int kCs = 10, kMosi = 11, kSck = 12, kMiso = 13;
constexpr const char* kMount = "/sd";

sdmmc_card_t* g_card = nullptr;
sdmmc_host_t g_host = SDSPI_HOST_DEFAULT();

static bool bus_up() {
  spi_bus_config_t bus = {};
  bus.mosi_io_num = kMosi;
  bus.miso_io_num = kMiso;
  bus.sclk_io_num = kSck;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4096;
  const esp_err_t e = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
  if (e != ESP_OK) Serial.printf("[fmt] spi_bus_initialize: %s\n", esp_err_to_name(e));
  return e == ESP_OK;
}

static esp_err_t mount(bool format) {
  esp_vfs_fat_sdmmc_mount_config_t cfg = {};
  cfg.format_if_mount_failed = format;
  cfg.max_files = 2;
  cfg.allocation_unit_size = 32 * 1024;  // 32 KB clusters: FAT32 on a 64 GB card, few FAT writes per photo
  sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
  dev.gpio_cs = static_cast<gpio_num_t>(kCs);
  dev.host_id = SPI2_HOST;
  g_host.slot = SPI2_HOST;
  return esp_vfs_fat_sdspi_mount(kMount, &g_host, &dev, &cfg, &g_card);
}

static void report() {
  uint64_t total = 0, free_b = 0;
  esp_vfs_fat_info(kMount, &total, &free_b);
  Serial.printf("[fmt] mounted: card \"%s\", %llu MB; filesystem %llu MB, %llu MB free\n", g_card->cid.name,
                ((uint64_t)g_card->csd.capacity * g_card->csd.sector_size) >> 20, total >> 20, free_b >> 20);
  static uint8_t buf[4096];
  for (size_t i = 0; i < sizeof(buf); ++i) buf[i] = static_cast<uint8_t>(i * 7);
  const char* path = "/sd/fmt_test.tmp";
  uint32_t t0 = millis();
  FILE* f = fopen(path, "wb");
  bool ok = f != nullptr;
  for (int i = 0; ok && i < 64; ++i) ok = fwrite(buf, 1, sizeof(buf), f) == sizeof(buf);
  if (f != nullptr) fclose(f);
  const uint32_t wms = millis() - t0;
  t0 = millis();
  f = fopen(path, "rb");
  size_t got = 0;
  bool same = f != nullptr;
  while (same) {
    static uint8_t rd[4096];
    const size_t n = fread(rd, 1, sizeof(rd), f);
    if (n == 0) break;
    same = memcmp(rd, buf, n) == 0;
    got += n;
  }
  if (f != nullptr) fclose(f);
  const uint32_t rms = millis() - t0;
  remove(path);
  Serial.printf("[fmt] test file 256 KB: write %s in %u ms, read %u bytes %s in %u ms, deleted\n", ok ? "ok" : "FAILED",
                (unsigned)wms, (unsigned)got, same && got == 64 * 4096 ? "matching" : "NOT MATCHING", (unsigned)rms);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n[fmt] ===== nightstand SD format (one-off) =====");
  if (!bus_up()) return;
  esp_err_t e = mount(false);
  if (e == ESP_OK) {
    Serial.println("[fmt] the card mounts as it is: NOT formatting");
    report();
    return;
  }
  Serial.printf("[fmt] the card does not mount (%s): formatting as FAT32 in 15 s; pull USB power to stop\n",
                esp_err_to_name(e));
  for (int i = 15; i > 0; --i) {
    Serial.printf("[fmt] %d\n", i);
    delay(1000);
  }
  Serial.println("[fmt] formatting (a minute or so on a 64 GB card)...");
  const uint32_t t0 = millis();
  e = mount(true);
  if (e != ESP_OK) {
    Serial.printf("[fmt] format or mount FAILED: %s\n", esp_err_to_name(e));
    return;
  }
  Serial.printf("[fmt] formatted in %u s\n", (unsigned)((millis() - t0) / 1000));
  report();
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last > 20000) {
    last = millis();
    Serial.println("[fmt] done; flash the firmware back");
  }
  delay(100);
}
